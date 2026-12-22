import contextlib
import hashlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import components


def pinned(names):
    data = b'x'
    digest = hashlib.sha256(data).hexdigest()
    git = hashlib.sha1(b'blob 1\0' + data).hexdigest()
    files = [dict(path=n, sha256=digest, bytes=1, git=git) for n in names]
    body = json.dumps(dict(source='s', revision='r', files=files), indent=2) + '\n'
    return dict(source='s', revision='r', files={n: [digest, 1] for n in names},
                manifest=hashlib.sha256(body.encode()).hexdigest())


class ComponentTests(unittest.TestCase):
    def prepare(self, root, names):
        with mock.patch.object(components, 'fetch', return_value=b'x') as fetch, \
                contextlib.redirect_stdout(io.StringIO()):
            try:
                components.prepare(root, 'part', pinned(names), True)
            finally:
                self.fetched = fetch.call_count

    def test_paths_are_checked_before_folders_appear(self):
        # Windows can prefix a path while another worker creates its folder.
        # Do it every time here, so the order of the work decides the result.
        resolve = Path.resolve
        with tempfile.TemporaryDirectory() as tmp:
            root = resolve(Path(tmp)) / 'in'

            def unsteady(path, strict=False):
                found = resolve(path, strict)
                return Path('\\\\?\\' + str(found)) if (root / 'part').exists() else found

            names = [f'folder/{i}.h' for i in range(12)]
            with mock.patch.object(Path, 'resolve', unsteady):
                self.prepare(root, names)
            self.assertEqual(self.fetched, 12)
            self.assertTrue(all((root / 'part' / n).read_bytes() == b'x' for n in names))

    def test_a_path_outside_the_root_stops_everything(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve() / 'in'
            with self.assertRaisesRegex(ValueError, 'Unexpected input path'):
                self.prepare(root, ['good.h', '../../outside.h'])
            self.assertEqual(self.fetched, 0)
            self.assertEqual(list(Path(tmp).iterdir()), [])


if __name__ == '__main__':
    unittest.main()
