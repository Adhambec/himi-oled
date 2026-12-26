"""Render the demo SSD1306 page buffers as one dependency-free SVG."""
import sys

lines = sys.stdin.read().splitlines()
if len(lines) != 9 or any(len(row) != 2048 for row in lines[1:]):
    raise SystemExit("Expected a demo header and eight 1 KiB frames")
print('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 552 148" width="1380" height="370">')
print('<title>HiMI OLED screens with sample data</title>')
print('<rect width="552" height="148" fill="#172536" rx="5"/>')
for idx, row in enumerate(lines[1:]):
    buf = bytes.fromhex(row)
    x, y = 8 + 136 * (idx % 4), 7 + 70 * (idx // 4)
    print(f'<g transform="translate({x} {y})" shape-rendering="crispEdges">')
    print('<rect width="128" height="64" fill="#030b14"/>')
    for low, high, color in [(0, 16, "#ffdf54"), (16, 64, "#5eebff")]:
        paths = []
        for j in range(low, high):
            start = None
            for i in range(129):
                lit = i < 128 and buf[j // 8 * 128 + i] & (1 << (j % 8))
                if lit and start is None:
                    start = i
                elif not lit and start is not None:
                    paths.append(f"M{start} {j}h{i - start}v1H{start}z")
                    start = None
        print(f'<path fill="{color}" d="{"".join(paths)}"/>')
    print('</g>')
print('</svg>')
