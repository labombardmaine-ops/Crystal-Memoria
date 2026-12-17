import json, base64, numpy as np
def load(path):
    m = json.load(open(path)); return m
def grid(p):
    sx, sy, sz = p['size']; b = base64.b64decode(p['voxels'] or '')
    out = np.zeros(sx*sy*sz, np.uint8); k = 0
    for i in range(0, len(b)-1, 2):
        out[k:k+b[i]] = b[i+1]; k += b[i]
    return out.reshape(sz, sy, sx).transpose(2, 1, 0)  # [x,y,z]
def rle(a):
    d = a.transpose(2, 1, 0).reshape(-1); out = []; i = 0; n = len(d)
    while i < n:
        v = d[i]; j = i
        while j < n and d[j] == v and j - i < 255: j += 1
        out += [j-i, int(v)]; i = j
    return base64.b64encode(bytes(out)).decode()
