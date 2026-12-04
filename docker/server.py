"""Single-process threaded container backend with persistent storage and traces."""
import hmac
import importlib.util
import logging
import os
from pathlib import Path
import signal
import sys
from flask import abort, jsonify, request
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'packaging'))
from logging_policy import TimestampWriter

ROOT = Path(__file__).resolve().parent.parent
PROXY_FORWARD_HEADERS = (
    'Forwarded',
    'X-Forwarded-For',
    'X-Forwarded-Host',
    'X-Forwarded-Proto',
    'X-Real-IP',
    'CF-Connecting-IP',
    'True-Client-IP',
)


def is_loopback_host(host):
    value = (host or '').strip().lower()
    if not value:
        return False
    if value.startswith('['):
        end = value.find(']')
        if end == -1:
            return False
        name = value[1:end]
        rest = value[end + 1:]
        if rest and (not rest.startswith(':') or not rest[1:].isdigit()):
            return False
        return name == '::1'
    name, sep, port = value.partition(':')
    if sep and not port.isdigit():
        return False
    return name in ('127.0.0.1', 'localhost')


def create_app(data_dir=None, public_url=None, lan_url=None, log_dir=None, trace_enabled=True,
               file_origins=None, local_admin_bypass=None):
    spec = importlib.util.spec_from_file_location('riffserver', ROOT/'server/riffapi-local.py')
    backend = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(backend)
    data = Path(data_dir or os.environ.get('RERIFF_DATA_DIR', '/data')).resolve()
    backend.DATA_DIR = str(data)
    backend.CLASSES_DIR = str(data/'classes')
    backend.FILES_DIR = str(data/'files')
    logs = Path(log_dir).resolve() if log_dir is not None else data
    if trace_enabled:
        logs.mkdir(parents=True, exist_ok=True)
    backend.LOG_FILE = str(logs/'requests.log') if trace_enabled else os.devnull
    public = (public_url if public_url is not None else os.environ.get('RERIFF_PUBLIC_URL', '')).strip().rstrip('/')
    lan = (lan_url if lan_url is not None else os.environ.get('RERIFF_LAN_URL', '')).strip().rstrip('/')
    backend.FILE_ORIGINS = {
        key: backend._identity_module.origin(value)
        for key, value in (file_origins if file_origins is not None else
                           {'public': public, 'lan': lan}).items() if value
    }
    backend.TRACE_ENABLED = bool(trace_enabled)
    backend.ensure_dirs()

    def admin_password_state():
        expected = os.environ.get('RERIFF_ADMIN_PASSWORD', '')
        if not expected:
            return None
        credentials = request.authorization
        if credentials is None or credentials.type != 'basic' or credentials.username is None:
            return False
        expected_user = os.environ.get('RERIFF_ADMIN_USER', 'admin')
        try:
            return (hmac.compare_digest(credentials.username, expected_user) and
                    hmac.compare_digest(credentials.password or '', expected))
        except TypeError:
            return False

    def allow_local_admin_bypass():
        if local_admin_bypass is not None:
            return bool(local_admin_bypass)
        value = os.environ.get('RERIFF_ADMIN_LOCAL_BYPASS', '0').strip().lower()
        return value in ('1', 'true', 'yes', 'on')

    def is_direct_loopback():
        if request.remote_addr not in ('127.0.0.1', '::1'):
            return False
        if not is_loopback_host(request.host):
            return False
        return not any(header in request.headers for header in PROXY_FORWARD_HEADERS)

    def require_admin():
        if request.path != '/admin' and not request.path.startswith('/admin/'):
            return
        if allow_local_admin_bypass() and is_direct_loopback():
            return
        expected_token = os.environ.get('RERIFF_ADMIN_TOKEN', '')
        supplied_token = request.headers.get('X-ReRiff-Admin-Token', '')
        if expected_token and hmac.compare_digest(supplied_token, expected_token):
            return
        password_state = admin_password_state()
        if password_state:
            return
        if password_state is False:
            response = jsonify(error='Administrator authentication required')
            response.status_code = 401
            response.headers['WWW-Authenticate'] = 'Basic realm="ReRiff admin", charset="UTF-8"'
            return response
        abort(403)

    backend.app.before_request(require_admin)
    balance_spec = importlib.util.spec_from_file_location('reriff_balance', ROOT/'Progression/balance.py')
    balance = importlib.util.module_from_spec(balance_spec)
    balance_spec.loader.exec_module(balance)
    progression_spec = importlib.util.spec_from_file_location('reriff_multiplayer', ROOT/'Progression/multiplayer.py')
    progression = importlib.util.module_from_spec(progression_spec)
    progression_spec.loader.exec_module(progression)
    identity = backend._identity_module.server_id(data)
    capabilities = progression.register(backend.app, data, identity, balance)
    balance.register_endpoint(backend.app, data, identity, capabilities)
    spec = importlib.util.spec_from_file_location('reriff_trace', ROOT/'trace-server.py')
    trace = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(trace)
    if trace_enabled:
        trace.instrument(backend, logs/'traces')
    return backend.app


def main():
    sys.stdout = TimestampWriter(sys.stdout)
    sys.stderr = TimestampWriter(sys.stderr)
    from waitress import create_server
    logging.basicConfig(level=logging.INFO)
    app = create_app()
    # One process retains the backend's shared storage lock; Waitress serves
    # concurrent game/admin requests using threads, not independent workers.
    server = create_server(app, host='0.0.0.0', port=5144, threads=8,
                           max_request_body_size=16*1024*1024, channel_timeout=120)

    def stop(signum, frame):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    try:
        server.run()
    except KeyboardInterrupt:
        pass
    finally:
        server.task_dispatcher.shutdown()
        server.close()


if __name__ == '__main__':
    main()
