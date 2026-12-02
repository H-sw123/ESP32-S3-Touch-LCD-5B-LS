#!/usr/bin/env python3
"""Discover maintained product examples, never bundled examples or generated projects."""
import argparse
import json
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[3]
NAME = re.compile(r'^[0-9]{2}_[a-z0-9]+(?:_[a-z0-9]+)*$')
EXCLUDED = {'components', 'managed_components', 'libraries', 'third_party', 'third-party',
            'vendor', 'backup', 'backups', 'archive', 'deprecated', 'factory', 'firmware', 'build'}

def discover(root, framework):
    if framework not in ('esp-idf', 'arduino'):
        raise ValueError(f'Unsupported framework: {framework}')
    base = root / 'examples' / framework
    projects = []
    for path in sorted(base.rglob('CMakeLists.txt' if framework == 'esp-idf' else '*.ino')):
        rel = path.relative_to(base)
        if any(part in EXCLUDED or part.startswith(('.', 'build')) for part in rel.parts[:-1]):
            continue
        if framework == 'esp-idf' and not re.search(r'\bproject\s*\(', path.read_text()):
            continue
        directory = path.parent
        name = directory.name
        if not NAME.fullmatch(name):
            raise ValueError(f'Invalid first-party name: {directory.relative_to(root)}')
        if framework == 'arduino' and path.stem != name:
            raise ValueError(f'Sketch filename must match directory: {path.relative_to(root)}')
        if name in {p['name'] for p in projects}:
            raise ValueError(f'Duplicate {framework} example name: {name}')
        projects.append({'name': name, 'path': directory.relative_to(root).as_posix(), 'target': 'esp32s3'})
    if not projects:
        raise ValueError(f'Empty {framework} matrix: no first-party examples')
    return projects

def select(projects, selector):
    # Accept only exact canonical paths or names; never interpret shell patterns.
    if selector == 'all':
        return projects
    selected = [p for p in projects if selector in (p['name'], p['path'])]
    if not selected:
        raise ValueError(f'Invalid selector: {selector!r}; use all, an example name, or its repository-relative path')
    return selected

def matrix(root, framework, selector='all'):
    selected = select(discover(root, framework), selector)
    product = json.loads((root / '.github/product.json').read_text())
    pins = product['esp_idf']['versions'] if framework == 'esp-idf' else [product['arduino']['core']]
    return {'include': [dict(p, version=v) for p in selected for v in pins]}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('framework', choices=['esp-idf', 'arduino'])
    p.add_argument('selector', nargs='?', default='all')
    args = p.parse_args()
    try:
        print(json.dumps(matrix(ROOT, args.framework, args.selector)))
    except ValueError as e:
        p.error(str(e))

if __name__ == '__main__':
    main()
