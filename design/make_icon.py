"""Build SpeedyNote.ico and icon.h from the two Antigravity A variants."""
import io, struct
from pathlib import Path

import pymupdf
from PIL import Image

DESIGN = Path(__file__).resolve().parent
SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)


def render(size):
    source = DESIGN / 'antigravity' / 'icon' / ('A-small.svg' if size <= 32 else 'A.svg')
    with pymupdf.open(source) as doc:
        page = doc[0]
        scale = 4 * size / page.rect.width
        pix = page.get_pixmap(matrix=pymupdf.Matrix(scale, scale), alpha=True)
        # MuPDF returns premultiplied alpha. Keep it through downsampling.
        image = Image.frombytes('RGBa', (pix.width, pix.height), pix.samples)
        return image.resize((size, size), Image.Resampling.LANCZOS).convert('RGBA')


def dib(image):
    size = image.width
    pixels = image.tobytes('raw', 'BGRA', 0, -1)
    mask = bytes(((size + 31) // 32) * 4 * size)
    return struct.pack('<IiiHHIIiiII', 40, size, size * 2, 1, 32, 0,
                       len(pixels) + len(mask), 0, 0, 0, 0) + pixels + mask


if __name__ == '__main__':
    head = struct.pack('<HHH', 0, 1, len(SIZES))
    offset = 6 + 16 * len(SIZES)
    body = b''
    header = '#pragma once\n// Made from design/antigravity/icon/A.svg and A-small.svg by design/make_icon.py.\n'
    for size in SIZES:
        image = render(size)
        buf = io.BytesIO()
        image.save(buf, 'PNG', optimize=True)
        png = buf.getvalue()
        data = png if size == 256 else dib(image)
        head += struct.pack('<BBBBHHII', size % 256, size % 256, 0, 0, 1, 32, len(data), offset + len(body))
        body += data
        header += 'static const unsigned char icon%d[]={%s};\n' % (size, ','.join(map(str, png)))
    header += """static QIcon appIcon(){
    static QIcon icon;
    if(icon.isNull())for(const auto &[data,size]:std::initializer_list<std::pair<const unsigned char*,unsigned>>{%s}){
        QPixmap p;p.loadFromData(data,size,"PNG");icon.addPixmap(p);
    }
    return icon;
}
""" % ','.join('{icon%d,sizeof icon%d}' % (s, s) for s in SIZES)
    (DESIGN.parent / 'SpeedyNote.ico').write_bytes(head + body)
    (DESIGN.parent / 'icon.h').write_text(header, encoding='utf8', newline='\n')
    print(len(header), len(head + body))
