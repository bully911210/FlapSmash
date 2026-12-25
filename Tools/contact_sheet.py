"""Puts many screenshots on one sheet. Usage: contact_sheet.py OUT.jpg COLUMNS WIDTH PICTURE..."""
import sys
from PIL import Image

out, columns, width = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
pictures = [Image.open(p).convert("RGB") for p in sys.argv[4:]]
height = max(int(width * p.height / p.width) for p in pictures)
sheet = Image.new("RGB", (width * columns, height * -(-len(pictures) // columns)))
for i, p in enumerate(pictures):
    sheet.paste(p.resize((width, int(width * p.height / p.width))), (i % columns * width, i // columns * height))
sheet.save(out)
