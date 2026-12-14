"""Identity persistence and a one-time migration against isolated data stores."""
import concurrent.futures
import importlib.util
import json
import os
import shutil
from pathlib import Path
import tempfile
import unittest
import uuid
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
SERVER = ROOT / 'vendor/riffapi-local-extended'
spec = importlib.util.spec_from_file_location('identity_fixture', SERVER / 'server_identity.py')
identity = importlib.util.module_from_spec(spec)
spec.loader.exec_module(identity)


class ServerIdentityTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.data = Path(self.temp.name)
        (self.data / 'classes/FileData').mkdir(parents=True)
        (self.data / 'files').mkdir()
        (self.data / 'files/track.bin').write_bytes(b'original track bytes')
        self.file = self.data / 'classes/FileData/existing-song.json'
        self.record = {'objectId': 'existing-song', 'username': 'existing-player',
                       'data': {'__type': 'File', 'name': 'track.bin',
                                'url': 'http://192.0.2.10:5144/files/track.bin'},
                       'unrelated': 'http://192.0.2.10:5144/admin'}
        self.original = json.dumps(self.record).encode()
        self.file.write_bytes(self.original)

    def test_request_log_timestamps_every_line(self):
        module_spec = importlib.util.spec_from_file_location('timestamp_backend', SERVER / 'riffapi-local.py')
        backend = importlib.util.module_from_spec(module_spec)
        module_spec.loader.exec_module(backend)
        backend.LOG_FILE = str(self.data / 'timestamps.log')
        backend.log_line('first\n  continuation\n日本語')
        lines=Path(backend.LOG_FILE).read_text().splitlines()
        self.assertEqual([line[27:] for line in lines],['first','  continuation','日本語'])
        for line in lines:self.assertRegex(line,r'^\[\d{4}-.*\.\d{3}Z\] ')

    def test_identity_survives_restart_and_concurrent_initialization(self):
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
            values = list(pool.map(lambda _: identity.server_id(self.data), range(32)))
        self.assertEqual(len(set(values)), 1)
        self.assertEqual(str(uuid.UUID(values[0])), values[0])
        self.assertEqual(identity.server_id(self.data), values[0])
        self.assertNotEqual(identity.server_id(self.data / 'another-store'), values[0])

    def test_migration_preserves_ids_files_and_original_backup(self):
        result = identity.migrate_file_origins(self.data, 'http://192.0.2.10:5144',
                                               'https://reriff.example.net/')
        changed = json.loads(self.file.read_text())
        self.assertEqual(changed['data']['url'], 'https://reriff.example.net/files/track.bin')
        self.assertEqual(changed['objectId'], self.record['objectId'])
        self.assertEqual(changed['username'], self.record['username'])
        self.assertEqual(changed['unrelated'], self.record['unrelated'])
        self.assertEqual((self.data / 'files/track.bin').read_bytes(), b'original track bytes')
        saved = next((self.data / 'migrations').glob('*/classes/FileData/existing-song.json'))
        self.assertEqual(saved.read_bytes(), self.original)
        again = identity.migrate_file_origins(self.data, result['from'], result['to'])
        self.assertEqual(result, again)
        self.assertEqual(result['changedObjects'], 1)
        self.assertEqual(saved.read_bytes(), self.original)

    def test_other_origins_and_missing_files_are_not_adopted(self):
        self.record['data']['url'] = 'https://another.example/files/track.bin'
        self.file.write_text(json.dumps(self.record))
        identity.migrate_file_origins(self.data, 'http://192.0.2.10:5144', 'https://reriff.example.net')
        self.assertEqual(json.loads(self.file.read_text()), self.record)

    def test_invalid_identity_is_not_replaced(self):
        (self.data / 'server-id').write_text('broken')
        with self.assertRaises(ValueError):
            identity.server_id(self.data)
        self.assertEqual((self.data / 'server-id').read_text(), 'broken')

    def test_invalid_record_aborts_before_changing_any_object(self):
        (self.file.parent / 'z-broken.json').write_text('broken')
        with self.assertRaises(ValueError):
            identity.migrate_file_origins(self.data, 'http://192.0.2.10:5144', 'https://reriff.example.net')
        self.assertEqual(self.file.read_bytes(), self.original)

    def test_container_aliases_coexist_with_optional_local_logging(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            shutil.copytree(SERVER, root / 'server')
            shutil.copytree(ROOT / 'Progression', root / 'Progression', ignore=shutil.ignore_patterns('__pycache__'))
            shutil.copy2(ROOT / 'scripts/trace-server.py', root / 'trace-server.py')
            spec = importlib.util.spec_from_file_location('container_alias_logging', ROOT / 'docker/server.py')
            wrapper = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(wrapper)
            wrapper.ROOT = root
            for enabled in (False, True):
                logs = root / ('logs-enabled' if enabled else 'logs-disabled')
                app = wrapper.create_app(root / 'data', 'https://reriff.example.net',
                                         'http://192.0.2.10:5144', log_dir=logs,
                                         trace_enabled=enabled)
                client = app.test_client()
                first = client.get('/', headers={'Host': 'reriff.example.net'})
                second = client.get('/', headers={'Host': '192.0.2.10:5144'})
                self.assertEqual(first.json['serverId'], second.json['serverId'])
                upload = client.post('/files/logging-test.bin', data=b'preserve payload',
                                     content_type='application/octet-stream')
                self.assertEqual(upload.json['url'], 'https://reriff.example.net/files/logging-test.bin')
                self.assertEqual(logs.exists(), enabled)
                if enabled:
                    app.config['MAX_CONTENT_LENGTH'] = 64
                    self.assertEqual(client.post('/files/large', data=b'x' * 128).status_code, 413)


    def _backend(self):
        module_spec = importlib.util.spec_from_file_location('security_backend', SERVER / 'riffapi-local.py')
        backend = importlib.util.module_from_spec(module_spec)
        module_spec.loader.exec_module(backend)
        backend.DATA_DIR = str(self.data)
        backend.CLASSES_DIR = str(self.data / 'classes')
        backend.FILES_DIR = str(self.data / 'files')
        backend.LOG_FILE = str(self.data / 'requests.log')
        with patch.dict(os.environ, {'RERIFF_MIGRATE_FROM_ORIGIN': ''}):
            backend.ensure_dirs()
        return backend



    def test_request_limits_are_bounded(self):
        backend = self._backend()
        client = backend.app.test_client()
        response = client.post('/batch', json={'requests': [
            {'method': 'GET', 'path': '/classes/Score'} for _ in range(101)]})
        self.assertEqual(response.status_code, 400)
        self.assertEqual(backend.app.config['MAX_CONTENT_LENGTH'], 16 * 1024 * 1024)
        previous = backend.app.config['MAX_CONTENT_LENGTH']
        try:
            backend.app.config['MAX_CONTENT_LENGTH'] = 64
            response = client.post('/files/oversized.bin', data=b'x' * 256)
            self.assertEqual(response.status_code, 413)
        finally:
            backend.app.config['MAX_CONTENT_LENGTH'] = previous

    def test_user_secrets_are_hashed_redacted_and_logout_revokes(self):
        backend = self._backend()
        client = backend.app.test_client()
        login = client.get('/login?username=alice&password=secret')
        self.assertEqual(login.status_code, 200)
        self.assertIn('sessionToken', login.json)
        for field in ('password', 'passwordHash', 'passwordSalt'):
            self.assertNotIn(field, login.json)
        stored = json.loads(next((self.data / 'classes/_User').glob('*.json')).read_text())
        self.assertNotIn('password', stored)
        self.assertIn('passwordHash', stored)
        for response in (
                client.get('/classes/_User'),
                client.get('/classes/_User/' + stored['objectId']),
                client.post('/batch', json={'requests': [
                    {'method': 'GET', 'path': '/classes/_User'}]}),
                client.get('/admin/api/classes/_User')):
            text = response.get_data(as_text=True)
            for field in backend.SECRET_USER_FIELDS:
                self.assertNotIn(field, text)
        self.assertEqual(client.get('/login?username=alice&password=wrong').status_code, 403)
        second = client.get('/login?username=alice&password=secret').json['sessionToken']
        self.assertEqual(client.post('/logout', headers={'X-Parse-Session-Token': second}).status_code, 200)
        self.assertEqual(client.get('/users/me', headers={'X-Parse-Session-Token': second}).status_code, 404)

    def test_include_pointers_and_queries_redact_user_secrets(self):
        backend = self._backend()
        client = backend.app.test_client()
        login = client.get('/login?username=alice&password=secret')
        self.assertEqual(login.status_code, 200)
        uid = login.json['objectId']
        token = login.json['sessionToken']
        for cls_name in ('_User', '@User'):
            created = client.post('/classes/Score', json={
                'SongID': 'ptr-song',
                'owner': {'__type': 'Pointer', 'className': cls_name, 'objectId': uid},
            })
            self.assertEqual(created.status_code, 200)
        included = client.get('/classes/Score?include=owner')
        self.assertEqual(included.status_code, 200)
        self.assertEqual(len(included.json['results']), 2)
        for row in included.json['results']:
            self.assertEqual(row['owner']['username'], 'alice')
            for field in backend.SECRET_USER_FIELDS:
                self.assertNotIn(field, row['owner'])
        text = included.get_data(as_text=True)
        self.assertNotIn(token, text)
        for field in backend.SECRET_USER_FIELDS:
            self.assertNotIn(field, text)
        # Sanitized aliases to _User must redact and where-queries cannot probe secrets.
        for response in (
                client.get('/classes/@User'),
                client.get('/classes/@User/' + uid)):
            self.assertEqual(response.status_code, 200)
            body_text = response.get_data(as_text=True)
            self.assertNotIn(token, body_text)
            for field in backend.SECRET_USER_FIELDS:
                self.assertNotIn(field, body_text)
        oracle = client.get('/classes/_User?where=' + json.dumps({'sessionToken': token}))
        self.assertEqual(oracle.status_code, 200)
        self.assertEqual(oracle.json['results'], [])

    def test_user_class_protects_against_unauthenticated_and_cross_user_writes(self):
        backend = self._backend()
        client = backend.app.test_client()
        alice = client.get('/login?username=alice&password=secret').json
        bob = client.get('/login?username=bob&password=other').json
        alice_id, alice_tok = alice['objectId'], alice['sessionToken']
        bob_id, bob_tok = bob['objectId'], bob['sessionToken']
        # Unauthenticated direct writes (including sanitized @User alias) are rejected.
        for cls_name in ('_User', '@User'):
            self.assertEqual(client.post('/classes/' + cls_name, json={'username': 'evil', 'password': 'pw'}).status_code, 403)
            self.assertEqual(client.put('/classes/' + cls_name + '/' + alice_id, json={'password': 'hacked'}).status_code, 403)
            self.assertEqual(client.delete('/classes/' + cls_name + '/' + alice_id).status_code, 403)
        # Cross-user writes with another user's session token are rejected.
        self.assertEqual(client.put('/classes/_User/' + alice_id, json={'displayName': 'hijack'},
                                    headers={'X-Parse-Session-Token': bob_tok}).status_code, 403)
        self.assertEqual(client.delete('/classes/_User/' + alice_id,
                                       headers={'X-Parse-Session-Token': bob_tok}).status_code, 403)
        # Batch writes targeting _User are also rejected without the target user's session.
        batch = client.post('/batch', json={'requests': [
            {'method': 'POST', 'path': '/classes/_User', 'body': {'username': 'batch-evil'}},
            {'method': 'PUT', 'path': '/classes/_User/' + alice_id, 'body': {'password': 'hacked'}},
            {'method': 'DELETE', 'path': '/classes/_User/' + alice_id},
        ]})
        self.assertEqual(batch.status_code, 200)
        for item in batch.json:
            self.assertIn('error', item)
            self.assertEqual(item['error']['code'], 206)
        # Authenticated self-update cannot tamper with internal auth fields or steal another username.
        for field in ('passwordHash', 'passwordSalt', 'sessionToken'):
            self.assertEqual(client.put('/classes/_User/' + alice_id, json={field: 'forged'},
                                        headers={'X-Parse-Session-Token': alice_tok}).status_code, 403)
        self.assertEqual(client.put('/classes/_User/' + alice_id, json={'username': 'bob'},
                                    headers={'X-Parse-Session-Token': alice_tok}).status_code, 400)
        # Authenticated self-update works for normal fields and hashes password changes.
        self.assertEqual(client.put('/classes/_User/' + alice_id,
                                    json={'displayName': 'Alice', 'password': 'new-secret'},
                                    headers={'X-Parse-Session-Token': alice_tok}).status_code, 200)
        stored = json.loads((self.data / 'classes/_User' / (alice_id + '.json')).read_text())
        self.assertEqual(stored['displayName'], 'Alice')
        self.assertNotIn('password', stored)
        self.assertEqual(client.get('/login?username=alice&password=secret').status_code, 403)
        refreshed_tok = client.get('/login?username=alice&password=new-secret').json['sessionToken']
        # Revoked session cannot delete after logout.
        self.assertEqual(client.post('/logout', headers={'X-Parse-Session-Token': refreshed_tok}).status_code, 200)
        self.assertEqual(client.delete('/classes/_User/' + alice_id,
                                       headers={'X-Parse-Session-Token': refreshed_tok}).status_code, 403)
        # Self-delete with active session succeeds, and admin delete endpoint works.
        self.assertEqual(client.delete('/classes/_User/' + bob_id,
                                       headers={'X-Parse-Session-Token': bob_tok}).status_code, 200)
        self.assertFalse((self.data / 'classes/_User' / (bob_id + '.json')).exists())
        self.assertEqual(client.delete('/admin/api/classes/_User/' + alice_id).status_code, 200)
        self.assertFalse((self.data / 'classes/_User' / (alice_id + '.json')).exists())

    def test_regex_rejects_backtracking_patterns_and_request_log_redacts_login_query(self):
        backend = self._backend()
        client = backend.app.test_client()
        self.assertEqual(client.post('/classes/Score', json={'SongID': 'a' * 40 + '!', 'Title': 'Rock Anthem'}).status_code, 200)
        # Normal substring/anchored regex still works.
        normal = client.get('/classes/Score?where=' + json.dumps({'Title': {'$regex': '^rock.*anthem$', '$options': 'i'}}))
        self.assertEqual(normal.status_code, 200)
        self.assertEqual(len(normal.json['results']), 1)
        # Pathological backtracking patterns are rejected immediately without hanging.
        for bad in ('(a+)+$', '(a|aa)+$', '([a-z]+)*$', '(a+)\\1', '(?=a+b)a+', 'a{1,500}', 'a+a+a+a+b'):
            with self.subTest(pattern=bad):
                self.assertFalse(backend.is_safe_regex(bad))
                resp = client.get('/classes/Score', query_string={'where': json.dumps({'SongID': {'$regex': bad}})})
                self.assertEqual(resp.status_code, 200)
                self.assertEqual(resp.json['results'], [])
        # Standalone request logging must never write /login passwords into requests.log.
        resp = client.get('/login?username=alice&password=SUPER_SECRET_PASSWORD')
        self.assertEqual(resp.status_code, 200)
        log_text = Path(backend.LOG_FILE).read_text(encoding='utf-8')
        self.assertNotIn('SUPER_SECRET_PASSWORD', log_text)
        self.assertNotIn('password=', log_text)
        self.assertIn('GET /login', log_text)

    def test_path_traversal_is_rejected(self):
        backend = self._backend()
        client = backend.app.test_client()
        with self.assertRaises(backend.InvalidName):
            backend.safe_name('..')
        response = client.post('/batch', json={'requests': [
            {'method': 'GET', 'path': '/classes/../song-catalog'}]})
        self.assertEqual(response.status_code, 400)
        self.assertGreaterEqual(client.get('/classes/..').status_code, 400)
        self.assertGreaterEqual(client.post('/files/..%2F..%2Fserver-id', data=b'x').status_code, 400)
        outside = self.data / 'outside.json'
        outside.write_text('{}')
        (self.data / 'files/link.ghost').symlink_to(outside)
        self.assertGreaterEqual(client.get('/files/link.ghost').status_code, 400)
        (self.data / 'files/internal.ghost').symlink_to(self.data / 'files/track.bin')
        self.assertEqual(client.get('/files/internal.ghost').status_code, 400)
        client.post('/classes/Ref', json={'target': {'__type': 'Pointer', 'className': '..', 'objectId': 'song-catalog'}})
        self.assertEqual(client.get('/classes/Ref?include=target').status_code, 400)
        (self.data / 'classes/Link').symlink_to(self.data / 'classes/FileData', target_is_directory=True)
        self.assertEqual(client.get('/classes/Link').status_code, 400)
        response = client.post('/batch', json={'requests': [
            {'method': 'POST', 'path': '/classes/SecurityTest', 'body': {'A': 1}}]})
        self.assertIn('success', response.json[0])

    def test_files_are_attachments_with_nosniff_and_sandbox(self):
        backend = self._backend()
        client = backend.app.test_client()
        uploaded = client.post('/files/safe.ghost', data=b'payload', content_type='application/octet-stream')
        self.assertEqual(uploaded.status_code, 201)
        response = client.get('/files/safe.ghost')
        self.assertEqual(response.status_code, 200)
        self.assertEqual(response.data, b'payload')
        self.assertEqual(response.headers['Content-Type'], 'application/octet-stream')
        self.assertEqual(response.headers['Content-Disposition'], 'attachment; filename="safe.ghost"')
        self.assertEqual(response.headers['X-Content-Type-Options'], 'nosniff')
        self.assertEqual(response.headers['Content-Security-Policy'], 'sandbox')

    def test_hostnames_expose_same_identity_and_api_is_not_cacheable(self):
        module_spec = importlib.util.spec_from_file_location('identity_backend', SERVER / 'riffapi-local.py')
        backend = importlib.util.module_from_spec(module_spec)
        module_spec.loader.exec_module(backend)
        backend.DATA_DIR = str(self.data)
        backend.CLASSES_DIR = str(self.data / 'classes')
        backend.FILES_DIR = str(self.data / 'files')
        backend.LOG_FILE = str(self.data / 'requests.log')
        with patch.dict(os.environ, {'RERIFF_MIGRATE_FROM_ORIGIN': ''}):
            backend.ensure_dirs()
        client = backend.app.test_client()
        values = []
        for host in ('192.0.2.10:5144', 'reriff.example.net'):
            response = client.get('/classes/Version', headers={'Host': host})
            values.append(response.json['results'][0]['ServerID'])
            self.assertEqual(response.json['results'][0]['Ver'], 100)
            self.assertEqual(response.headers['X-ReRiff-Server-ID'], values[-1])
            self.assertIn('no-store', response.headers['Cache-Control'])
        self.assertEqual(values[0], values[1])
        self.assertEqual(client.get('/').json['serverId'], values[0])

    def test_public_and_lan_files_share_store_without_rewriting_it(self):
        module_spec = importlib.util.spec_from_file_location('alias_backend', SERVER / 'riffapi-local.py')
        backend = importlib.util.module_from_spec(module_spec)
        module_spec.loader.exec_module(backend)
        backend.DATA_DIR = str(self.data)
        backend.CLASSES_DIR = str(self.data / 'classes')
        backend.FILES_DIR = str(self.data / 'files')
        backend.LOG_FILE = str(self.data / 'requests.log')
        backend.FILE_ORIGINS = {'public': 'https://reriff.example.net', 'lan': 'http://192.0.2.10:5144'}
        client = backend.app.test_client()
        before = self.file.read_bytes()
        ids = []
        # No external network is needed for either view of these existing records.
        with patch('urllib.request.urlopen', side_effect=AssertionError('Unexpected network access')):
            for host, expected in [('reriff.example.net', 'https://reriff.example.net'),
                                   ('192.0.2.10:5144', 'http://192.0.2.10:5144')]:
                response = client.get('/classes/FileData/existing-song', headers={'Host': host})
                self.assertEqual(response.status_code, 200)
                self.assertEqual(response.json['data']['url'], expected + '/files/track.bin')
                ids.append(response.headers['X-ReRiff-Server-ID'])
                uploaded = client.post('/files/new.bin', data=b'shared bytes', headers={'Host': host})
                self.assertEqual(uploaded.json['url'], expected + '/files/new.bin')
                downloaded = client.get('/files/new.bin', headers={'Host': host})
                self.assertEqual(downloaded.data, b'shared bytes')
        self.assertEqual(ids[0], ids[1])
        self.assertEqual(self.file.read_bytes(), before)
        self.assertEqual(client.get('/', headers={'Host': 'reriff.example.net'}).json['addresses'], backend.FILE_ORIGINS)

    def test_forwarded_host_cannot_invent_an_unconfigured_origin(self):
        aliases = {'public': 'https://reriff.example.net', 'lan': 'http://192.0.2.10:5144'}
        self.assertEqual(identity.client_origin(aliases, 'reriff.example.net', 'http://reriff.example.net/'), aliases['public'])
        self.assertEqual(identity.client_origin(aliases, '192.0.2.10:5144', 'http://192.0.2.10:5144/'), aliases['lan'])
        self.assertEqual(identity.client_origin(aliases, 'unknown.example', 'http://unknown.example/'), aliases['public'])
        value = {'__type': 'File', 'name': 'track.bin', 'url': 'https://unrelated.example/files/track.bin'}
        self.assertFalse(identity.remap_file_urls(value, set(aliases.values()), aliases['lan'], self.data / 'files'))


if __name__ == '__main__':
    unittest.main()
