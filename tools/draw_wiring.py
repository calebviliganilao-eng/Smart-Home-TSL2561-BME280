"""Draw the wiring guide as a labeled schematic and PNG."""
from pathlib import Path
from xml.sax.saxutils import escape
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parents[1]
image = Image.new('RGB', (1200, 920), '#f5f7fa')
draw = ImageDraw.Draw(image)
svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="920" viewBox="0 0 1200 920">',
       '<rect width="1200" height="920" fill="#f5f7fa"/>']


def label(x, y, value, size=20, color='#17263a'):
    font = ImageFont.truetype('C:/Windows/Fonts/arial.ttf', size)
    draw.text((x, y), value, font=font, fill=color, anchor='ls')
    svg.append(f'<text x="{x}" y="{y}" font-family="Arial,sans-serif" font-size="{size}" fill="{color}">{escape(value)}</text>')


def box(x, y, w, h, fill='#ffffff'):
    draw.rounded_rectangle((x, y, x+w, y+h), radius=12, fill=fill, outline='#65788d', width=2)
    svg.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="12" fill="{fill}" stroke="#65788d" stroke-width="2"/>')


def wire(points, color):
    draw.line(points, fill=color, width=4, joint='curve')
    coords = ' '.join(f'{x},{y}' for x, y in points)
    svg.append(f'<polyline points="{coords}" fill="none" stroke="{color}" stroke-width="4" stroke-linejoin="round"/>')


label(35, 42, 'ESP32 DevKit V1 wiring', 30)
label(35, 70, 'Follow printed pin names. Pin positions vary by board. Disconnect USB before wiring.', 17)
box(30, 95, 260, 390, '#e3edf8')
label(48, 127, 'Sensor ESP32', 23)
colors = ['#ce3737', '#303a46', '#2675c9', '#bd7615']
names = ['3V3', 'GND', 'GPIO21 / SDA', 'GPIO22 / SCL']
for i, name in enumerate(names):
    y = 177 + i*73
    label(48, y+6, name, 19)
    wire([(250, y), (420, y)], colors[i])
for i, (name, y) in enumerate(zip(names, [177, 250, 323, 396])):
    # Separate labeled nets keep the shared bus readable without crossing wires.
    label(445, y+6, name, 18, colors[i])
for x, title in [(675, 'TSL2561'), (925, 'BME280')]:
    box(x, 105, 225, 310)
    label(x+10, 137, title, 19)
    for i, signal in enumerate(['VCC → 3V3', 'GND → GND', 'SDA → GPIO21', 'SCL → GPIO22']):
        label(x+10, 181+i*49, signal, 16, colors[i])
label(935, 390, 'CSB → 3V3', 15)
label(935, 410, 'SDO → GND', 15)
label(675, 453, 'Both sensors share the same four named connections.', 17)
box(30, 510, 260, 325, '#e3edf8')
label(48, 545, 'Plug ESP32', 23)
for i, (name, dest, color) in enumerate([
    ('GPIO26', 'Relay IN1', '#bd7615'), ('GND', 'Relay GND', '#303a46'),
    ('GPIO27', 'External button → GND', '#8056bb'),
    ('GPIO2', 'Onboard LED (if fitted)', '#2675c9')]):
    y = 590 + i*48
    label(48, y+6, name, 19)
    wire([(250, y), (420, y)], color)
    label(435, y+6, dest, 19, color)
box(825, 535, 340, 282)
label(845, 570, 'Relay power', 22)
label(845, 606, 'VCC → rated supply', 19)
label(845, 641, '5V VIN only for compatible 5V modules.', 15)
label(845, 670, '3.3V modules need regulated 3.3V.', 15)
label(845, 704, 'Connect supply GND to ESP32 GND.', 15)
label(845, 742, 'Check 3.3V input compatibility.', 15)
label(845, 775, 'Firmware assumes active LOW.', 15)
label(35, 875, 'Keep mains disconnected. The two ESP32 boards communicate through Wi-Fi.', 19)
label(35, 902, 'BOOT must be released during reset. Do not connect 5V to ESP32 GPIO.', 17)
svg.append('</svg>')
(root / 'wiring-tsl2561-bme280.svg').write_text('\n'.join(svg), encoding='utf-8')
image.save(root / 'wiring-tsl2561-bme280.png')
