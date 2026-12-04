"""Bundled LAN backend, owned by one game installation."""
import argparse
import importlib.util
import json
import logging
import os
from pathlib import Path
import signal
import socket
import sys
import secrets
import threading
import time
from host_process import file_lock
try:
    from logging_policy import TimestampWriter, timestamp_text
except ModuleNotFoundError:
    import sys
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'packaging'))
    from logging_policy import TimestampWriter, timestamp_text


from local_server import LocalServer, atomic, stamp, lan_addresses


def restrict_local_controls(app):
    from flask import request, abort

    @app.before_request
    def require_local_control():
        if (request.path.startswith('/reriff-local/') or
                request.path == '/admin' or request.path.startswith('/admin/')):
            if request.remote_addr != '127.0.0.1':
                abort(403)


def create_lan_app(factory, server):
    # Reuse the backend's Host-matched aliases and owned-file URL remapping.
    origins = {'public': server.address}
    origins.update({f'lan{index}': address for index, address in enumerate(lan_addresses(server.config['port']))})
    app = factory(log_dir=server.logs, trace_enabled=server.logging,
                  file_origins=origins, local_admin_bypass=True)
    restrict_local_controls(app)
    return app


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True)
    args = parser.parse_args()
    sys.stdout = TimestampWriter(sys.stdout)
    sys.stderr = TimestampWriter(sys.stderr)
    server = LocalServer(args.root)
    token = os.environ.get('RERIFF_LOCAL_TOKEN', '')
    if len(token) != 64:
        raise ValueError('Start this server through the ReRiff launcher.')
    instance_id = secrets.token_hex(16)
    server.control.mkdir(parents=True, exist_ok=True)
    lock = file_lock(server.control/'server.lock', blocking=False)
    lock.__enter__()
    package = Path(__file__).resolve().parent
    if not (package/'server/riffapi-local.py').is_file():
        raise RuntimeError('This runtime does not include the optional backend.')
    os.environ['RERIFF_DATA_DIR'] = str(server.data)
    # Advertise direct local interfaces only; do not inherit public-server or
    # migration settings from the desktop environment.
    os.environ['RERIFF_PUBLIC_URL'] = server.address
    os.environ.pop('RERIFF_LAN_URL', None)
    os.environ.pop('RERIFF_MIGRATE_FROM_ORIGIN', None)
    sys.path.insert(0, str(package/'server'))
    spec = importlib.util.spec_from_file_location('reriff_backend_entry', package/'docker/server.py')
    backend = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(backend)
    logging.basicConfig(level=logging.INFO)
    # Reserve the port before opening persistent data. An existing listener
    # must fail startup without touching the backend's files.
    listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE if os.name == 'nt' else socket.SO_REUSEADDR, 1)
    listener.bind(('0.0.0.0', server.config['port']))
    app = create_lan_app(backend.create_app, server)
    app.add_url_rule('/reriff-local/status', 'reriff_local_status', lambda: {'instance_id': instance_id})
    from waitress import create_server
    http = create_server(app, sockets=[listener], threads=8,
                         max_request_body_size=16*1024*1024, channel_timeout=120)
    if os.name == 'nt':
        from flask import request, abort
        def shutdown():
            time.sleep(.1)
            http.task_dispatcher.shutdown()
            # Wake and close the socket map on Waitress's own I/O thread.
            http.trigger.pull_trigger(lambda: http.asyncore.close_all(map=http._map))
        def request_stop():
            if request.remote_addr != '127.0.0.1' or not secrets.compare_digest(request.headers.get('X-ReRiff-Local-Token', ''), token):
                abort(403)
            threading.Thread(target=shutdown, daemon=True).start()
            return {'stopping': True}
        app.add_url_rule('/reriff-local/stop', 'reriff_local_stop', request_stop, methods=['POST'])
    record = {'pid': os.getpid(), 'start': stamp(os.getpid()), 'owner': server.owner, 'token': token, 'instance_id': instance_id}
    atomic(server.record_path, json.dumps(record)+'\n')
    def stop(signum, frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    try:
        http.run()
    except KeyboardInterrupt:
        pass
    finally:
        http.task_dispatcher.shutdown()
        http.close()
        if server.record() == record:
            server.record_path.unlink(missing_ok=True)
        lock.__exit__(None, None, None)


if __name__ == '__main__':
    main()
