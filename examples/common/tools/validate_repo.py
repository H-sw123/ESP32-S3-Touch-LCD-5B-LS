#!/usr/bin/env python3
"""Static repository validation and public-content scan; no firmware compilation."""
import argparse
import json
import pathlib
import re
import subprocess
import sys
import yaml
from discover_examples import ROOT, discover, matrix
sys.path.insert(0, str(ROOT / 'examples/esp-idf/components/waveshare_esp_boards/tools'))
from generate_board import COMPONENT, BOARD, header

def check(selector='all'):
    product = json.loads((ROOT / '.github/product.json').read_text())
    all_projects = discover(ROOT, 'esp-idf') + discover(ROOT, 'arduino')
    if selector != 'all' and not any(selector in (p['name'], p['path']) for p in all_projects):
        raise ValueError(f'Invalid selector: {selector!r}; use all, an example name, or its repository-relative path')
    libraries = ROOT / 'examples/arduino/libraries'
    pins = {}
    for name in ('ESP32_Display_Panel', 'lvgl', 'ESP32_IO_Expander', 'esp-lib-utils'):
        properties = dict(line.split('=', 1) for line in (libraries / name / 'library.properties').read_text().splitlines()
                          if '=' in line and not line.startswith('#'))
        pins[name] = properties['version']
        assert re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', pins[name]), f'Unpinned library: {name}'
        assert not list((libraries / name).rglob('*.ino')), f'Bundled library sketches: {name}'
    assert product['target'] == 'esp32s3'
    assert product['board_manager']['board'] == BOARD.name
    board_properties = (libraries / 'board_config/library.properties').read_text()
    for name, version in pins.items():
        assert f'{name} (={version})' in board_properties, f'Board library pin drift: {name}'
    assert (libraries / 'lvgl/include/lvgl/lvgl.h').is_file(), 'LVGL 9.6 requires its public include tree'
    for wrapper in (libraries / 'board_config/src').iterdir():
        if wrapper.suffix not in {'.c', '.h'}:
            continue
        for relative in re.findall(r'^#include "([^"]+)"', wrapper.read_text(), re.MULTILINE):
            target = (wrapper.parent / relative).resolve()
            assert target.is_relative_to(ROOT) and target.is_file(), f'Broken product wrapper: {wrapper.name}'
    sketch = ROOT / 'examples/arduino/examples/01_board_test/01_board_test.ino'
    assert '#include <waveshare_board_test.h>' in sketch.read_text()
    assert not re.search(r'^#include "\.\./', sketch.read_text(), re.MULTILINE), 'Sketch depends on its original directory'

    for framework, count in [('esp-idf', 2), ('arduino', 1)]:
        projects = discover(ROOT, framework)
        assert len(projects) == 1, f'Inventory drift: {framework}'
        assert len(matrix(ROOT, framework)['include']) == count
        for project in projects:
            for selector in ('all', project['name'], project['path']):
                assert len(matrix(ROOT, framework, selector)['include']) == count
    assert (COMPONENT / 'include/waveshare_hw.h').read_text() == header(), 'Stale hardware constants'
    # User-supplied legacy TOUCH is an audit reference, never a build component.
    reference = ROOT / 'examples/esp-idf/components/TOUCH'
    shared = [p.name for p in COMPONENT.parent.iterdir() if p.is_dir() and p != reference]
    assert shared == ['waveshare_esp_boards'], shared
    project_cmake = (ROOT / 'examples/esp-idf/01_board_test/CMakeLists.txt').read_text()
    assert 'set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components/waveshare_esp_boards")' in project_cmake
    component_dependencies = yaml.safe_load((COMPONENT / 'idf_component.yml').read_text())['dependencies']
    assert 'espressif/esp_lvgl_adapter' not in component_dependencies
    assert 'lvgl/lvgl' not in component_dependencies
    assert re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+(?:~[0-9]+)?', component_dependencies['espressif/esp_board_manager']['version'])
    manifests = list((ROOT / 'examples').glob('esp-idf/*/main/idf_component.yml'))
    for manifest in manifests:
        dependencies = yaml.safe_load(manifest.read_text())['dependencies']
        board_path = dependencies['waveshare_esp_boards']['path']
        assert not pathlib.Path(board_path).is_absolute(), 'Board dependency must be portable'
        assert (manifest.parent / board_path).resolve() == COMPONENT.resolve(), 'Board discovery path mismatch'
        assert dependencies['lvgl/lvgl']['version'] == pins['lvgl']
        assert re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+(?:~[0-9]+)?', dependencies['espressif/esp_lvgl_adapter'])
    for workflow in (ROOT / '.github/workflows').glob('*.yml'):
        yaml.safe_load(workflow.read_text())
    files = subprocess.check_output(['git', 'ls-files', '--cached', '--others', '--exclude-standard', '-z'], cwd=ROOT).decode().split('\0')
    forbidden = [r'/home/[a-z][^/\s]*/', r'/Users/[A-Za-z][^/\s]*/', r'[A-Z]:\\(?:Users|Shared)\\',
                 r'https?://(?:192\.168\.|10\.\d+\.|127\.0\.0\.1)', r'-----BEGIN (?:RSA |OPENSSH )?PRIVATE KEY-----',
                 r'gh[pousr]_[A-Za-z0-9]{30,}']
    for name in files:
        # Hardware PDFs and reference images are not UTF-8 maintenance text.
        if not name or pathlib.Path(name).suffix.lower() in {'.pdf', '.png', '.jpg', '.jpeg', '.webp', '.gif'}:
            continue
        file = ROOT / name
        assert file.suffix.lower() not in {'.bin', '.zip', '.elf', '.o', '.a'}, f'Generated artifact: {name}'
        # Upstream source/notice formatting is preserved verbatim, never normalized.
        if any(file.is_relative_to(libraries / library) for library in pins):
            continue
        content = file.read_text(errors='strict')
        if not file.is_relative_to(reference):
            assert not any(line.rstrip() != line for line in content.splitlines()), f'Trailing whitespace: {name}'
            assert not content or content.endswith('\n'), f'Missing final newline: {name}'
        assert not any(re.search(pattern, content) for pattern in forbidden), f'Public-content leak: {name}'
        assert not file.suffix.lower() in {'.bin', '.zip', '.elf', '.o'}, f'Generated artifact: {name}'
    print('PASS: inventory, names, selectors, matrix, board constants, dependency pins, workflows, public-content scan')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--selector', default='all')
    args = parser.parse_args()
    check(args.selector)
