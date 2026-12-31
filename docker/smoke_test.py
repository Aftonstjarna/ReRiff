#!/usr/bin/env python3
"""Exercise the real image on an isolated port/volume; leave the live server alone."""
import argparse
import base64
import http.client
import json
from pathlib import Path
import subprocess
import time
import urllib.error
import urllib.request
import urllib.parse
import uuid


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine',default='docker')
    parser.add_argument('--image',default='reriff-server:local')
    args=parser.parse_args()
    name='reriff-smoke-'+uuid.uuid4().hex[:10]
    volume=name+'-data'

    def engine(*command):
        return subprocess.check_output([args.engine,*command],text=True).strip()

    opener=urllib.request.build_opener(urllib.request.ProxyHandler({}))

    def request(path,method='GET',body=None,mime='application/json',headers=None):
        if isinstance(body,dict):body=json.dumps(body).encode()
        req=urllib.request.Request(base+path,data=body,method=method,headers={'Content-Type':mime,**(headers or {})})
        with opener.open(req,timeout=5) as response:
            data=response.read()
            return response.status,data

    def ready():
        deadline=time.monotonic()+20
        while time.monotonic()<deadline:
            try:
                if json.loads(request('/')[1]).get('server')=='RiffApiLocal':return
            except (OSError,ValueError,urllib.error.URLError):pass
            time.sleep(.2)
        raise RuntimeError('Container did not become ready')

    engine('volume','create',volume)
    try:
        engine('run','-d','--name',name,'--read-only','--tmpfs','/tmp','--cap-drop=all',
               '--security-opt=no-new-privileges','-p','127.0.0.1::5144','-v',volume+':/data',
               '-e','RERIFF_BALANCE_CREATOR_REWARD_RATE=2','-e','RERIFF_ADMIN_TOKEN=smoke-admin',
               '-e','RERIFF_ADMIN_USER=admin','-e','RERIFF_ADMIN_PASSWORD=smoke-pass',args.image)
        port=engine('port',name,'5144/tcp').splitlines()[0].rsplit(':',1)[1]
        base='http://127.0.0.1:'+port
        ready()
        identity=json.loads(request('/')[1])['serverId']
        assert str(uuid.UUID(identity))==identity
        assert json.loads(request('/classes/Version')[1])['results'][0]['ServerID']==identity
        policy=json.loads(request('/reriff/balance')[1])
        assert policy['serverId']==identity
        assert policy['balance']['coins']['creator_rate']=='2'
        assert policy['balance']['discounts']['mode']=='interval'
        assert policy['balance']['discounts']['start']=='0.2'
        assert policy['balance']['discounts']['maximum']=='0.5'
        assert policy['balance']['discounts']['diminishing_interval']==5
        assert not policy['capabilities']['progressionEnforced']
        assert engine('exec',name,'id','-u')=='10001'
        try:
            request('/admin')
            raise AssertionError('admin was exposed without credentials')
        except urllib.error.HTTPError as error:
            assert error.code==401
            assert 'Basic' in error.headers['WWW-Authenticate']
        wrong='Basic '+base64.b64encode(b'admin:wrong').decode('ascii')
        try:
            request('/admin',headers={'Authorization':wrong})
            raise AssertionError('admin accepted a wrong password')
        except urllib.error.HTTPError as error:
            assert error.code==401
        right='Basic '+base64.b64encode(b'admin:smoke-pass').decode('ascii')
        assert request('/admin',headers={'Authorization':right})[0]==200
        assert request('/admin',headers={'X-ReRiff-Admin-Token':'smoke-admin'})[0]==200
        request('/classes/News','POST',{'ID':17,'Status':'Active','enTitle':'Normal news','en':'Announcement survives'})
        news=json.loads(request('/classes/News',headers={'X-ReRiff-Client-Version':'0.0.0'})[1])['results']
        assert news[0]['objectId']=='ReRiffServerStatus'
        assert news[0]['enTitle']=='Exit to update ReRiff'
        assert any(row.get('en')=='Announcement survives' for row in news)
        assert not any(row['objectId']=='RiffApiLocalNews' for row in news)
        version=(Path(__file__).resolve().parents[1]/'VERSION').read_text().strip()
        same=json.loads(request('/classes/News',headers={'X-ReRiff-Client-Version':version})[1])['results'][0]
        assert same['enTitle']=='ReRiff server'
        unknown=json.loads(request('/classes/News')[1])['results'][0]
        assert 'unknown' in unknown['en']
        _,data=request('/classes/Score','POST',{'Score':12345,'SongID':'container-smoke'})
        oid=json.loads(data)['objectId']
        binary=b'\x00\xffghost-smoke'*128
        status,data=request('/files/container.ghost','POST',binary,'application/octet-stream')
        assert status==201
        assert json.loads(data)['url']==base+'/files/container.ghost'
        assert request('/files/container.ghost')[1]==binary
        with opener.open(base+'/files/container.ghost',timeout=5) as response:
            assert response.headers['Content-Type']=='application/octet-stream'
            assert response.headers['Content-Disposition']=='attachment; filename="container.ghost"'
            assert response.headers['X-Content-Type-Options']=='nosniff'
            assert response.headers['Content-Security-Policy']=='sandbox'
        try:
            request('/batch','POST',{'requests':[{'method':'GET','path':'/classes/../song-catalog'}]})
            raise AssertionError('batch path traversal was accepted')
        except urllib.error.HTTPError as error:
            assert error.code==400
        try:
            request('/files/..%2F..%2Fserver-id','POST',b'x','application/octet-stream')
            raise AssertionError('path traversal was accepted')
        except urllib.error.HTTPError as error:
            assert error.code==400
        # Two clients have cached the same source under different server IDs.
        request('/classes/Score','POST',{'Score':54321,'SongID':'second-cache','Owner':'second'})
        manifest={'songs':[{'song_id':song,'sha256':'a'*64,'title':'Shared','artist':'Test'}
                           for song in ('container-smoke','second-cache')]}
        assert json.loads(request('/reriff/songs/register','POST',manifest)[1])['registered']==2
        def shared_scores():
            for song in ('container-smoke','second-cache'):
                where=urllib.parse.urlencode({'where':json.dumps({'SongID':song}),'order':'-Score'})
                scores=json.loads(request('/classes/Score?'+where)[1])['results']
                assert [row['Score'] for row in scores]==[54321,12345]
        shared_scores()
        login=json.loads(request('/login?username=container-test&password=TRACE_SECRET')[1])
        token=login['sessionToken']
        users=request('/classes/_User')[1].decode()
        assert all(field not in users for field in ('password', 'sessionToken', 'passwordHash', 'passwordSalt'))
        assert request('/logout','POST',{},headers={'X-Parse-Session-Token':token})[0]==200
        try:
            request('/users/me',headers={'X-Parse-Session-Token':token})
            raise AssertionError('logout did not revoke token')
        except urllib.error.HTTPError as error:
            assert error.code==404
        conn=http.client.HTTPConnection('127.0.0.1',int(port),timeout=5)
        try:
            conn.putrequest('POST','/files/oversized')
            conn.putheader('Content-Type','application/octet-stream')
            conn.putheader('Content-Length',str(16*1024*1024+1))
            conn.endheaders()
            assert conn.getresponse().status==413
        finally:
            conn.close()
        engine('exec',name,'python','/app/docker/healthcheck.py')
        engine('restart',name)
        # Engines may reassign an ephemeral host port on restart.
        port=engine('port',name,'5144/tcp').splitlines()[0].rsplit(':',1)[1]
        base='http://127.0.0.1:'+port
        ready()
        assert json.loads(request('/')[1])['serverId']==identity
        assert json.loads(request('/reriff/balance')[1])['balanceRevision']==policy['balanceRevision']
        assert json.loads(request('/classes/Version')[1])['results'][0]['ServerID']==identity
        assert json.loads(request('/classes/Score/'+oid)[1])['Score']==12345
        shared_scores()
        assert request('/files/container.ghost')[1]==binary
        trace=engine('exec',name,'python','-c',"from pathlib import Path; print(''.join(p.read_text() for p in Path('/data/traces').glob('*.jsonl')))")
        assert 'TRACE_SECRET' not in trace
        assert '[redacted]' in trace
        assert 'container.ghost' in trace
        public_test="""import importlib.util,tempfile
from pathlib import Path
spec=importlib.util.spec_from_file_location('container_server','/app/docker/server.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
with tempfile.TemporaryDirectory() as tmp:
 app=module.create_app(Path(tmp),'https://riff.example.test','http://192.0.2.10:5144')
 client=app.test_client()
 response=client.post('/files/public.ghost',data=b'ghost',content_type='application/octet-stream')
 assert response.json['url']=='https://riff.example.test/files/public.ghost'
 record=client.post('/classes/FileData',json={'data':{'__type':'File','name':'public.ghost','url':response.json['url']}}).json['objectId']
 for host,origin in [('riff.example.test','https://riff.example.test'),('192.0.2.10:5144','http://192.0.2.10:5144')]:
  data=client.get('/classes/FileData/'+record,headers={'Host':host}).json
  assert data['data']['url']==origin+'/files/public.ghost'
  assert client.get('/files/public.ghost',headers={'Host':host}).data==b'ghost'
 assert client.get('/',headers={'Host':'riff.example.test'}).json['serverId']==client.get('/',headers={'Host':'192.0.2.10:5144'}).json['serverId']
"""
        engine('exec',name,'python','-c',public_test)
        print('PASS: version-aware News and normal announcements, non-root/read-only image, admin page, healthcheck, scores and ghosts across restart, credential redaction, public file URL')
    except Exception:
        subprocess.run([args.engine,'logs',name],check=False)
        raise
    finally:
        subprocess.run([args.engine,'rm','-f',name],stdout=subprocess.DEVNULL,check=False)
        subprocess.run([args.engine,'volume','rm',volume],stdout=subprocess.DEVNULL,check=False)


if __name__=='__main__':main()
