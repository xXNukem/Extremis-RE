#!/usr/bin/env python3
"""Generate an offline contact sheet next to inventory_playback.py's traces. No image copies."""
import argparse
import csv
from html import escape
from pathlib import Path

PROFILES = (
    'ES · 960×720 · originales', 'ES · 1280×720 · simples · ojo de pez',
    'FR · 1260×540 · originales · clásico', 'EN · 960×600 · simples · varias armas',
    'FR · 1280×720 · simples · códigos', 'EN · 960×720 · originales · códigos',
)
# The identifiers correspond to captures in the instrumented scenario.
PAIRS = [
    ('Intercambio de reserva', '05-exchange', '05-exchange', 'oxygen', True),
    ('Dosis visibles después de Z', '16-injectors', '16-injectors', 'injector', True),
    ('X · Sustituir el depósito activo', '01-reserve', '02-swapped-film', 'oxygen'),
    ('Cancelar deja intactas las dos botellas', '05-exchange', '06-cancel', 'oxygen'),
    ('Cambiar el 25 % por el 100 % y reabrir', '04-full', '09-partial', 'oxygen'),
    ('Aceptar la botella menor y volver al nivel', '10-keep', '13-backtrack', 'oxygen'),
    ('Z · Curar y rechazar la segunda dosis', '14-used-film', '15-rejected', 'injector'),
    ('Un punto de daño · Usar la segunda ranura', '18-use', '19-healed', 'injector'),
    ('Dejar el inyector vacío', '20-refill', '21-refilled', 'injector'),
    ('Recoger la bomba y abrir la taquilla vacía', '22-mine', '24-deposit', 'mine'),
    ('Depositar la reserva y regresar', '25-selected', '27-backtrack', 'mine'),
    ('Recuperar la reserva', '27-backtrack', '28-recovered', 'mine'),
    ('SML 1F · Intercambiar dos armas de la misma familia', '29-gun', '31-old-gun', 'gun'),
    ('Batería · Conservar el 35 %', '33-replace', '35-old-cell', 'cell'),
    ('Tarjetas · Elegir C003 para recibir C004', '35e-return-card', '35g-left-card', 'c'),
    ('Recorrer los 30 niveles y volver al 13', '35g-left-card', '35h-sweep', 'c'),
    ('Muerte y continuación con CARTOON0', '35i-game-over', '36-checkpoint', 'injector'),
    ('Continuación y partida nueva', '37-pristine', '38-new', 'oxygen'),
]
HEADER = """<!doctype html><html lang="es"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Inventario · Extremis RE</title>
<style>
*{box-sizing:border-box}body{background:#101615;color:#f0f3ed;margin:0 auto;max-width:1220px;
font:16px/1.5 system-ui,sans-serif;padding:3vw}header{max-width:820px}h1{font-size:clamp(2rem,5vw,4rem);
line-height:1;margin:.3em 0;letter-spacing:-.05em}h2{font-size:1.28rem;margin-top:2.5rem}
small,code,b{color:#bcf66f;font:600 .85rem/1.65 ui-monospace,monospace}
p,figcaption{color:#c4cfc8}nav{background:#101615;position:sticky;top:0;padding:12px 0;
border-bottom:1px solid #465451}select{font:inherit;background:#25302e;color:white;border:1px solid #718477;
padding:.5em;max-width:100%;border-radius:4px}a{color:#9fe0dd}figure{margin:0;min-width:0;background:#1a2422}
figure a{display:block}img{display:block;width:100%;height:auto;image-rendering:pixelated}
figcaption{padding:12px 16px;font-size:.94rem}div{display:grid;grid-template-columns:1fr 1fr;gap:14px}
@media(max-width:680px){div{grid-template-columns:1fr}nav{position:static}}
</style><header><small>EXTREMIS RE &nbsp; / &nbsp; EXT-INV-001</small>
<h1>Inventario y taquillas</h1>
<p>Capturas del juego con entradas SDL programadas. Los dos primeros pares comparan versiones
si hay una referencia local. Los demás siguen las operaciones en la partida de prueba.
Cada imagen abre el fotograma original.</p>
<p>El oxígeno y la batería se miden en ticks. El valor hexadecimal corresponde a la palabra
de la pared. En las ranuras, 0 indica un recipiente vacío y −1 indica ausencia.</p></header>"""


def record(directory):
    with (directory / 'trace.csv').open(newline='') as stream:
        return {r['capture']: r for r in csv.DictReader(stream) if r['capture']}


def values(r, kind):
    if not r:
        return 'Fin de partida'
    data = {
        'oxygen': 'Activo {active} · Reserva {reserve}',
        'injector': 'Salud {hp} · Inyectores {slot1} / {slot2}',
        'mine': 'Bomba {mine} · Reserva {reserve}',
        'gun': 'Arma {weapon} · Munición {ammo}',
        'cell': 'Batería {battery}',
        'c': 'Oxígeno {active} · ' + ' / '.join(
            f'{"ECN"[n >> 12]}{n & 4095:03}' if n >= 0 else '−1'
            for n in (int(r[f'card{i}']) for i in range(1, 4))),
    }[kind].format(**r)
    word = r[kind + '_locker']
    if word:
        data += ' · Taquilla ' + ('vacía' if word == '65535' else f'0x{int(word):04X}')
    return escape(data.replace('-1', '−1'))


def section(path, root, index):
    current = record(path)
    reference = root / 'before-playback' / path.name
    old = record(reference) if (reference / 'trace.csv').is_file() else {}
    output = [f'<section id="p{index}"' + (' hidden' if index else '') + '>',
              f'<p><a href="playback/{path.name}/trace.csv">Traza CSV</a> · '
              f'<a href="playback/{path.name}/app.log">Registro SDL</a> · '
              f'<a href="playback/{path.name}/">Todas las capturas</a></p>']
    for title, left, right, kind, *comparison in PAIRS:
        if comparison and not old:
            continue
        if left == '35g-left-card' and right not in current:
            continue
        if left == '35i-game-over' and not (path / (left + '.png')).is_file():
            continue
        output.append(f'<h2>{escape(title)}</h2><div>')
        for first, name in [(True, left), (False, right)]:
            before = first and comparison
            frame = (reference if before else path) / (name + '.png')
            if not frame.is_file():
                raise FileNotFoundError(frame)
            src = frame.relative_to(root).as_posix()
            label = ('v0.5.3' if first else 'EXT-INV-001') if comparison else ('Inicio' if first else 'Resultado')
            row = (old if before else current).get(name)
            if row:
                label += ' · N' + row['level'] + ' · F' + row['frame']
            elif name != '35i-game-over':
                raise ValueError(f'No trace for {name}')
            output.append(f'<figure><a href="{src}"><img loading="lazy" src="{src}" '
                          f'alt="{escape(title)} · {label}"></a><figcaption><b>{label}</b>'
                          f'<br>{values(row,kind)}</figcaption></figure>')
        output.append('</div>')
    return '\n'.join(output + ['</section>'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='Build containing playback/ and optionally before-playback/')
    root = parser.parse_args().build
    paths = [root / 'playback' / f'{b}-{p}' for p in range(len(PROFILES)) for b in ('cpu', 'gpu')]
    paths = [p for p in paths if (p / 'trace.csv').is_file()]
    if not paths:
        parser.error('No traces found')
    parts = [HEADER, '<nav><select aria-label="Perfil de captura">']
    for path in paths:
        backend, n = path.name.split('-')
        parts.append(f'<option>{"CPU" if backend == "cpu" else "Metal"} · {PROFILES[int(n)]}</option>')
    parts.append('</select></nav>')
    parts.extend(section(path, root, i) for i, path in enumerate(paths))
    parts.append("""<script>
const select=document.querySelector('select');
select.onchange=()=>document.querySelectorAll('section').forEach((s,i)=>s.hidden=i!==select.selectedIndex);
select.onchange();
</script></html>""")
    (root / 'gallery.html').write_text('\n'.join(parts), encoding='utf-8')


if __name__ == '__main__':
    main()
