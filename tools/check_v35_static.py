import re, glob, wave
from PIL import Image

texs = sorted(glob.glob('assets/textures/*.jpg') + glob.glob('assets/textures/*.png'))
for p in texs:
    im = Image.open(p)
    im.load()
print('All', len(texs), 'textures decoded cleanly.')

wavs = sorted(glob.glob('assets/audio/*.wav'))
for w in wavs:
    with wave.open(w, 'rb') as wf:
        assert wf.getframerate() == 44100, f'{w} sr={wf.getframerate()}'
        assert wf.getsampwidth() == 2, f'{w} sw={wf.getsampwidth()}'
        assert wf.getnchannels() == 1, f'{w} ch={wf.getnchannels()}'
        assert wf.getnframes() > 0, f'{w} empty'
print('All', len(wavs), 'WAVs verified 44100 Hz 16-bit mono PCM.')

ah = open('src/audio.h').read()
ac = open('src/audio.cpp').read()
sfx_block = ah.split('enum class SfxId')[1].split('};')[0]
sfx_names = [l.strip().split('=')[0].rstrip(',').strip() for l in sfx_block.splitlines() if l.strip() and not l.strip().startswith('//') and l.strip() not in ('{', 'Count')]
bundled = re.findall(r'"audio/[^"]+\.wav"', ac)
overrides = re.findall(r'"sfx/[^"]+\.wav"', ac)
print(f'SfxId count={len(sfx_names)}, kBundled={len(bundled)}, kOverrides={len(overrides)}')
assert len(sfx_names) == len(bundled) == len(overrides), 'SfxId array mismatch!'

ch = open('src/city_world.h').read()
smb_block = ch.split('enum class StaticMatBucket')[1].split('};')[0]
smb_names = [l.strip().split('=')[0].rstrip(',').strip() for l in smb_block.splitlines() if l.strip() and not l.strip().startswith('//') and l.strip() not in ('{', 'Count')]
print('StaticMatBucket count=', len(smb_names), 'tail=', smb_names[-5:])

for sh in ('assets/shaders/pbr.hlsl', 'assets/shaders/post.hlsl'):
    s = open(sh).read()
    assert s.count('{') == s.count('}'), f'Brace mismatch in {sh}'
    assert s.count('(') == s.count(')'), f'Paren mismatch in {sh}'
    print(f'{sh}: braces={s.count("{")} parens={s.count("(")} OK')
