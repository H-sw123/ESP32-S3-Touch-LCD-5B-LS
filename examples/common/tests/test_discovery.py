import pathlib
import sys
import tempfile
import unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / 'examples/common/tools'))
from discover_examples import discover, select

class DiscoveryTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name)
    def make(self, framework, relative, filename=None):
        base = self.root / 'examples' / framework
        if framework == 'arduino':
            base /= 'examples'
        path = base / relative
        path.mkdir(parents=True, exist_ok=True)
        if framework == 'esp-idf':
            (path / 'CMakeLists.txt').write_text('project(test)\n')
        else:
            (path / (filename or path.name + '.ino')).write_text('void setup() {}\n')
    def test_selectors(self):
        for framework in ['esp-idf', 'arduino']:
            self.make(framework, '01_board_test')
            projects = discover(self.root, framework)
            canonical = 'examples/arduino/examples/01_board_test' if framework == 'arduino' else 'examples/esp-idf/01_board_test'
            for selector in ['all', '01_board_test', canonical]:
                self.assertEqual(select(projects, selector), projects)
            for invalid in ['', '*', '../01_board_test', 'missing', 'all; echo unexpected']:
                with self.assertRaisesRegex(ValueError, 'Invalid selector'):
                    select(projects, invalid)
    def test_empty_matrix(self):
        for framework in ['esp-idf', 'arduino']:
            with self.assertRaisesRegex(ValueError, 'Empty'):
                discover(self.root, framework)
    def test_duplicate(self):
        for framework in ['esp-idf', 'arduino']:
            self.make(framework, 'a/01_board_test')
            self.make(framework, 'b/01_board_test')
            with self.assertRaisesRegex(ValueError, 'Duplicate'):
                discover(self.root, framework)
    def test_exclusions(self):
        for framework in ['esp-idf', 'arduino']:
            self.make(framework, '01_board_test')
            for excluded in ['libraries/lib/examples', 'managed_components/x/examples', 'components/x/examples',
                             'backup', 'archive', 'deprecated', 'factory', 'build', 'third_party']:
                self.make(framework, excluded + '/InvalidName')
            self.assertEqual(len(discover(self.root, framework)), 1)
    def test_mismatch(self):
        self.make('arduino', '01_board_test', 'wrong.ino')
        with self.assertRaisesRegex(ValueError, 'filename'):
            discover(self.root, 'arduino')
    def test_bad_name(self):
        self.make('esp-idf', '01_BoardTest')
        with self.assertRaisesRegex(ValueError, 'Invalid first-party name'):
            discover(self.root, 'esp-idf')

if __name__ == '__main__':
    unittest.main()
