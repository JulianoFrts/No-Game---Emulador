"""Extract supplied EP42 ENC files and inventory ServerData correspondences.

Offline, standard-library only. Never modifies the client or active ServerData.
Attribute similarity is a search hint, not proof of equivalent server rules.
"""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import struct
import xml.etree.ElementTree as ET
import zlib


def unpack(data):
    if len(data) < 8:
        raise ValueError('ENC shorter than header/prefix')
    expected, = struct.unpack_from('<I', data)
    if expected > 256 * 1024 * 1024:
        raise ValueError('Declared output exceeds 256 MiB limit')
    payload = bytearray(data[4:])
    for i, key in enumerate(bytes.fromhex('92 65 67 57')):
        payload[i] ^= key
    stream = zlib.decompressobj(-15)
    plain = stream.decompress(payload, expected + 1)
    if len(plain) != expected or not stream.eof or stream.unused_data or stream.unconsumed_tail:
        raise ValueError('Size/DEFLATE validation failed for known ENC variant')
    return plain


def schema(root):
    groups = {}
    def visit(node, path):
        row = groups.setdefault(path, {'path': path, 'tag': node.tag, 'count': 0, 'attributes': set()})
        row['count'] += 1
        row['attributes'].update(node.attrib)
        for child in node:
            visit(child, path + '/' + child.tag)
    visit(root, root.tag)
    for row in groups.values():
        row['attributes'] = sorted(row['attributes'])
    return list(groups.values())


def normalized(value):
    return ''.join(c.lower() for c in value if c.isalnum())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--client-data', required=True, type=Path)
    parser.add_argument('--server-data', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    # A fresh destination makes previous evidence immutable.
    args.output.mkdir(parents=True, exist_ok=False)
    entries, candidates = [], []
    for source in sorted(args.client_data.rglob('*')):
        if not source.is_file() or source.suffix.lower() != '.enc':
            continue
        relative = source.relative_to(args.client_data)
        row = {'file': str(relative), 'source': str(source)}
        try:
            data = source.read_bytes()
            row.update(bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
            plain = unpack(data)
            try:
                tree = ET.fromstring(plain)
                row['kind'] = 'xml'
                row['schema'] = schema(tree)
                for part in row['schema']:
                    if part['attributes']:
                        candidates.append(dict(part, file=str(relative)))
            except ET.ParseError:
                row['kind'] = 'binary'
            target = args.output / 'extracted' / relative.with_suffix('.enc.' + ('xml' if row['kind'] == 'xml' else 'bin'))
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(plain)
            row.update(output=str(target), unpacked_bytes=len(plain), unpacked_sha256=hashlib.sha256(plain).hexdigest())
        except (ValueError, OSError, zlib.error) as exc:
            row['error'] = str(exc)
        entries.append(row)
    mappings = []
    for source in sorted(args.server_data.glob('*.xml')):
        row = {'server_file': source.name, 'sha256': hashlib.sha256(source.read_bytes()).hexdigest()}
        try:
            tree = ET.parse(source).getroot()
            row['schema'] = schema(tree)
            # Most represented attributed node avoids choosing a wrapper.
            parts = [part for part in row['schema'] if part['attributes']]
            main_part = max(parts, key=lambda part: part['count']) if parts else None
            row['record'] = main_part
            matches = []
            if main_part:
                attrs = {normalized(a) for a in main_part['attributes']} - {'order'}
                if len(attrs) >= 3:
                    for part in candidates:
                        other = {normalized(a) for a in part['attributes']}
                        common = attrs & other
                        score = len(common) / len(attrs)
                        if score >= .30 and len(common) >= 3:
                            matches.append({'client_file': part['file'], 'path': part['path'],
                                'count': part['count'], 'coverage': round(score, 4),
                                'shared_normalized_attributes': sorted(common),
                                'missing_normalized_attributes': sorted(attrs - other)})
            row['candidates'] = sorted(matches, key=lambda match: (-match['coverage'], -len(match['shared_normalized_attributes'])))[:5]
            row['status'] = 'candidate_requires_semantic_validation' if matches else 'no_structural_match_found'
        except (ET.ParseError, OSError) as exc:
            row['error'] = str(exc)
        mappings.append(row)
    result = {'format': 'ep42-data-audit-v1', 'client_data': str(args.client_data),
        'server_data': str(args.server_data), 'files': entries, 'server_correspondences': mappings,
        'limitations': ['Client data does not necessarily contain server-only rules, drops or spawn positions.',
            'Normalized attribute names suggest candidates only; IDs, units, semantics and required fields need validation.',
            'No active client files, runtime mounts or ServerData were replaced.']}
    (args.output / 'manifest.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    summary = defaultdict(int)
    for row in entries:
        summary['error' if 'error' in row else row['kind']] += 1
    lines = ['# Correspondência inicial EP42 — Cliente / ServerData', '',
        'Inventário de candidatos por estrutura; não é autorização técnica para copiar campos desconhecidos.', '',
        '| ServerData | Candidato ENC e caminho | Cobertura de nomes de atributos |', '|---|---|---|']
    for row in mappings:
        match = row.get('candidates', [None])[0] if row.get('candidates') else None
        lines.append('| ' + row['server_file'] + ' | ' + (match['client_file'] + ': ' + match['path'] if match else 'Sem correspondência estrutural suficiente') + ' | ' + (str(round(match['coverage']*100, 1)) + '%' if match else '—') + ' |')
    lines += ['', 'Não substituir arquivos ativos a partir deste ranking. O manifest contém campos ausentes, hashes e limites.']
    (args.output / 'CORRESPONDENCIA.md').write_text('\n'.join(lines)+'\n', encoding='utf-8')
    print(json.dumps({'extracted': dict(summary), 'server_files': len(mappings), 'output': str(args.output)}, ensure_ascii=False))


if __name__ == '__main__':
    main()
