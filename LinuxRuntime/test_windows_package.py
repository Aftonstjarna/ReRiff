"""Windows package rollback and ownership checks, also run on Microsoft Windows."""
import os
import io
import stat
import struct
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

sys.path.insert(0, str(Path(__file__).parent))
import host_process
from local_server import LocalServer
import windows_package

REQUIRED = ('entry.py','local_server.py','serve.py','host_process.py','server/riffapi-local.py',
            'Progression/balance.py','Progression/balance.json',
            'server/reriff-catalog.dll','server/reriff-news.dll','python-libs/flask/__init__.py','python-libs/waitress/__init__.py')


class WindowsPackageTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.server = LocalServer(Path(self.temp.name)/'Game ü with spaces/localserver')
        self.server.image = self.server.root/'windows-server/entry.py'
        self.server.image.parent.mkdir(parents=True)
        self.server.image.write_bytes(b'previous application')
        self.server.python.parent.mkdir(parents=True)
        self.server.python.write_bytes(b'private Python placeholder')
        self.saved = self.server.data/'scores.json'
        self.saved.parent.mkdir(parents=True)
        self.saved.write_bytes(b'saved scores')
        self.archive = self.server.root/'download.zip'

    def bundle(self, extra=()):
        with zipfile.ZipFile(self.archive,'w') as archive:
            for name in REQUIRED:
                archive.writestr(name,b'new application')
            for name in extra:
                # ZipInfo normally normalizes Windows separators on Windows.
                # Keep the deliberately malformed download path in this fixture.
                info = zipfile.ZipInfo('placeholder')
                info.filename = name
                archive.writestr(info,b'unsafe')

    def test_rejects_unsafe_windows_paths_without_replacing_application_or_data(self):
        for name in ('../escape','C:/escape','server\\escape','NUL.txt','server/name.','ENTRY.PY','bad?.txt','bad<name','bad|name','bad\x01name','bad\x7fname','COM9.log'):
            with self.subTest(name=name):
                self.bundle((name,))
                with self.assertRaisesRegex(ValueError,'Unsafe'):
                    windows_package.install(self.server,self.archive)
                self.assertEqual(self.server.image.read_bytes(),b'previous application')
                self.assertEqual(self.saved.read_bytes(),b'saved scores')
        self.assertFalse(list(self.server.root.glob('.windows-server-*')))

    def test_rejects_symlinks_and_file_directory_collisions(self):
        for entries in (('nested', 'nested/child'), ('nested/child', 'NESTED'), ('server',)):
            with self.subTest(entries=entries):
                self.bundle(entries)
                with self.assertRaisesRegex(ValueError, 'Unsafe'):
                    windows_package.install(self.server, self.archive)
        self.bundle()
        with zipfile.ZipFile(self.archive, 'a') as archive:
            link = zipfile.ZipInfo('link')
            link.create_system = 3
            link.external_attr = (stat.S_IFLNK | 0o777) << 16
            archive.writestr(link, 'target')
        with self.assertRaisesRegex(ValueError, 'Unsafe'):
            windows_package.install(self.server, self.archive)

    def test_stream_limit_counts_actual_bytes_across_members(self):
        self.bundle(('bomb',))
        original_open = zipfile.ZipFile.open
        def lying_open(bundle, name, *args, **kwargs):
            if isinstance(name, zipfile.ZipInfo) and name.filename == 'bomb':
                return io.BytesIO(b'x' * 100)
            return original_open(bundle, name, *args, **kwargs)
        with mock.patch.object(windows_package, 'MAX_EXTRACTED_BYTES', 150), \
             mock.patch.object(zipfile.ZipFile, 'open', lying_open):
            with self.assertRaisesRegex(ValueError, 'too large'):
                windows_package.install(self.server, self.archive)
        self.assertEqual(self.server.image.read_bytes(), b'previous application')

    def test_rejects_archive_with_forged_uncompressed_size(self):
        with zipfile.ZipFile(self.archive, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr('bomb', b'x' * (256 * 1024))
        data = bytearray(self.archive.read_bytes())
        central = data.index(b'PK\x01\x02')
        struct.pack_into('<I', data, central + 24, 1)
        self.archive.write_bytes(data)
        with self.assertRaises((ValueError, zipfile.BadZipFile)):
            windows_package.install(self.server, self.archive)
        self.assertEqual(self.server.image.read_bytes(), b'previous application')

    def test_failed_self_test_preserves_previous_install(self):
        self.bundle()
        with mock.patch.object(subprocess,'run',return_value=subprocess.CompletedProcess([],1,'','broken')):
            with self.assertRaisesRegex(RuntimeError,'self-test'):
                windows_package.install(self.server,self.archive)
        self.assertEqual(self.server.image.read_bytes(),b'previous application')
        self.assertEqual(self.saved.read_bytes(),b'saved scores')

    def test_success_replaces_only_application(self):
        self.bundle()
        with mock.patch.object(subprocess,'run',return_value=subprocess.CompletedProcess([],0,'','')):
            windows_package.install(self.server,self.archive)
        self.assertEqual(self.server.image.read_bytes(),b'new application')
        self.assertEqual(self.saved.read_bytes(),b'saved scores')
        self.assertTrue(self.server.config_path.is_file())
        self.assertFalse(list(self.server.root.glob('.windows-server-*')))

    def test_windows_ownership_rejects_different_python_and_creation_time(self):
        self.server.windows = True
        record = {'owner':self.server.owner,'pid':123,'start':'created','token':'0'*64}
        with mock.patch('local_server.stamp',return_value='created'), mock.patch('local_server.windows_identity',return_value=('created',str(self.server.python))):
            self.assertTrue(self.server.owned(record))
        for identity in (('reused',str(self.server.python)),('created',str(self.server.root/'other.exe')),None):
            with mock.patch('local_server.stamp',return_value='created'), mock.patch('local_server.windows_identity',return_value=identity):
                self.assertFalse(self.server.owned(record))

    @unittest.skipUnless(os.name == 'nt','Windows native process API')
    def test_native_windows_process_identity(self):
        created, executable = host_process.windows_identity(os.getpid())
        self.assertEqual(created,host_process.stamp(os.getpid()))
        self.assertEqual(os.path.normcase(os.path.realpath(executable)),os.path.normcase(os.path.realpath(sys.executable)))
        self.assertIsNone(host_process.windows_identity(0))


if __name__ == '__main__':
    unittest.main()
