# Dai pesi di SCNet (starrytong, MIT) a un file solo, in float a 16 bit, nell'ordine in cui li legge Scnet.cpp
import sys, struct, numpy as np, torch
s = torch.load(sys.argv[1], map_location='cpu', weights_only=True)
s = s.get('state_dict', s.get('state', s))
g = lambda k: s[k].numpy().astype('f4')
out = []
put = lambda a: out.append(np.ascontiguousarray(a).ravel())
used = set()
def G(k): used.add(k); return g(k)
# matrici sempre ingresso x uscita, con l'ingresso ordinato come lo raccoglie il programma
for e in range(3):
    p = f'encoder.{e}.'
    for b in range(3):
        w = G(p + f'SDlayer.convs.{b}.weight')[:, :, :, 0]            # out in k
        put(np.transpose(w, (2, 1, 0))); put(G(p + f'SDlayer.convs.{b}.bias'))
    for b, depth in enumerate((3, 2, 1)):
        for d in range(depth):
            q = p + f'conv_modules.{b}.layers.{d}.'
            put(G(q + '0.weight')); put(G(q + '0.bias'))
            put(np.transpose(G(q + '1.weight'), (2, 1, 0))); put(G(q + '1.bias'))
            put(np.transpose(G(q + '3.weight')[:, 0, :], (1, 0))); put(G(q + '3.bias'))
            put(G(q + '4.weight')); put(G(q + '4.bias'))
            put(G(q + '6.weight')[:, :, 0].T); put(G(q + '6.bias'))
    w = G(p + 'globalconv.weight'); put(np.transpose(w, (2, 3, 1, 0))); put(G(p + 'globalconv.bias'))
for i in range(6):
    p = f'separation_net.dp_modules.{i}.'
    for j in range(2):
        put(G(p + f'norm_layers.{j}.weight')); put(G(p + f'norm_layers.{j}.bias'))
        for r in ('', '_reverse'):
            ih, hh = G(p + f'lstm_layers.{j}.weight_ih_l0{r}'), G(p + f'lstm_layers.{j}.weight_hh_l0{r}')
            put(np.concatenate([ih, hh], 1).T)                          # (C+H) x 4H, porte i f g o
            put(G(p + f'lstm_layers.{j}.bias_ih_l0{r}') + G(p + f'lstm_layers.{j}.bias_hh_l0{r}'))
        put(G(p + f'linear_layers.{j}.weight').T); put(G(p + f'linear_layers.{j}.bias'))
for d in range(3):
    p = f'decoder.{d}.'
    w = G(p + '0.conv.weight'); C = w.shape[1] // 2
    put(np.transpose(w[:, :C] + w[:, C:], (2, 3, 1, 0))); put(G(p + '0.conv.bias'))     # l'ingresso e' ripetuto due volte: si sommano i pesi
    for b in range(3):
        w = G(p + f'1.convtrs.{b}.weight')[:, :, :, 0]                # in out k
        put(np.transpose(w, (0, 2, 1))); put(G(p + f'1.convtrs.{b}.bias'))
left = [k for k in s if k not in used]
print('non usati:', left)
x = np.concatenate(out); h = x.astype('f2')
print(x.size, 'max', abs(x).max(), 'inf', np.isinf(h).sum())
open('scnet.stem', 'wb').write(b'SCNET001' + struct.pack('<I', x.size) + h.tobytes())
