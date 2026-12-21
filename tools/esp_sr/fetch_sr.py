import json, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
SHA = "376985dc51ba8f801f524df898f760f5a315ddb3"
tree = json.load(open(sys.argv[1])); dest = sys.argv[2]
def want(p):
    s = p.split('/')
    if s[0] in ('docs', 'test_apps', '.gitlab', '.github') or p.startswith('.git'): return False
    if s[0] == 'lib': return len(s) > 2 and s[1] == 'esp32s3'
    if s[0] == 'esp-tts':
        if len(s) > 3 and s[1] == 'esp_tts_chinese': return s[2] in ('include', 'esp32s3')
        return len(s) <= 2
    if s[0] == 'model':
        if len(s) > 3 and s[1] == 'multinet_model': return s[2] in ('mn7_en', 'fst')
        if len(s) > 3: return False
        return True
    return True
files = [e for e in tree['tree'] if e['type'] == 'blob' and want(e['path'])]
print(len(files), 'files', sum(e['size'] for e in files) / 1e6, 'MB', flush=True)
def get(e):
    out = os.path.join(dest, e['path'])
    if os.path.exists(out) and os.path.getsize(out) == e['size']: return None
    os.makedirs(os.path.dirname(out), exist_ok=True)
    url = f"https://raw.githubusercontent.com/espressif/esp-sr/{SHA}/{e['path']}"
    for _ in range(30):
        subprocess.run(['curl', '-sS', '-L', '-C', '-', '--retry', '5', '--retry-all-errors', '--speed-time', '40', '--speed-limit', '2000', '-o', out, url], capture_output=True)
        if os.path.exists(out) and os.path.getsize(out) == e['size']: return None
        if os.path.exists(out) and os.path.getsize(out) > e['size']: os.remove(out)
    return e['path']
with ThreadPoolExecutor(6) as ex:
    bad = [b for b in ex.map(get, files) if b]
print('FAILED:', bad if bad else 'none', flush=True)
