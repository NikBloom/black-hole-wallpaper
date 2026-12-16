"""Extract the GLSL shaders and CONFIG values from the four HTML wallpapers into plain text files for the
native host (bhwall.exe), so one exe can run every version and the HTML files stay the single source of truth.
Usage: python gen_data.py   (writes native/data/<version>/*.glsl and cfg.txt)"""
import re, os, sys
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
VERS = {'ascii': 'black_hole_bg_ascii.html', 'standard': 'black_hole_bg.html',
        'hd': 'black_hole_bg_hd.html', 'nasa': 'black_hole_bg_nasa.html'}
for name, f in VERS.items():
    src = open(os.path.join(root, f), encoding='utf-8').read()
    blocks = dict(re.findall(r"const (\w+) = `(.*?)`;", src, re.S))
    # JS template substitution: ${COMMON} etc.
    def expand(t):
        return re.sub(r"\$\{(\w+)\}", lambda m: expand(blocks[m.group(1)]), t)
    out = os.path.join(here, 'data', name); os.makedirs(out, exist_ok=True)
    files = {'VERT': 'vert.glsl', 'GEO': 'geo.glsl', 'FRAG': 'frag.glsl', 'FRAG2': 'frag2.glsl'}
    for k, fn in files.items():
        if k in blocks:
            g = expand(blocks[k]).replace('#version 300 es', '#version 330 core')
            open(os.path.join(out, fn), 'w', encoding='utf-8', newline='\n').write(g)
    cfg = re.search(r"const CONFIG = \{(.*?)\n\};", src, re.S).group(1)
    cfg = re.sub(r"//.*", "", cfg)                      # drop comments
    lines = []
    for k, v in re.findall(r"(\w+):\s*(-?[\d.]+|'[^']*'|\"[^\"]*\")\s*[,\n]", cfg + "\n"):
        lines.append(f"{k}={v.strip(chr(39)).strip(chr(34))}")
    open(os.path.join(out, 'cfg.txt'), 'w', encoding='utf-8', newline='\n').write("\n".join(lines) + "\n")
    print(name, sorted(k for k in files if k in blocks), len(lines), 'config keys')
