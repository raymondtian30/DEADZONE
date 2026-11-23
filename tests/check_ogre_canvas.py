"""Check the top-down RGBA output of the native Metal Canvas diagnostics."""
import sys
from PIL import Image, ImageChops, ImageStat


def check_state(image):
    assert image.width % 1200 == 0
    dpi = image.width // 1200
    background = image.getpixel((0, 0))
    difference = ImageChops.difference(image, Image.new("RGB", image.size, background))
    assert difference.getbbox() == tuple(v * dpi for v in (60, 50, 80, 80))
    # Half-opacity red (alpha 128) over the compositor clear colour, blended in display values as legacy's Canvas
    # does (V04a; before it the sRGB drawable blended in linear light and gave 196, 77, 87).
    want = [round((255 * 128 if c == 0 else 0) / 255 + background[c] * 127 / 255) for c in range(3)]
    assert all(abs(a - b) <= 1 for a, b in zip(image.getpixel((75*dpi, 60*dpi)), want))


def check_shapes(image):
    dpi = image.width / 1200
    # Coordinates in the rotated, scaled local space of the diagnostic.
    def sample(x, y):
        return image.getpixel((int((160-2*y)*dpi), int((30+2*x)*dpi)))
    bg = image.getpixel((0, 0))
    orange, cyan = (255, 128, 0), (0, 255, 255)
    for x in (8, 22, 39, 56):
        assert sample(x, 9) == orange
    assert sample(8, 4) == bg and sample(62, 9) == bg
    for x, y in ((8, 23), (17, 24), (32, 24), (49, 24)):
        assert sample(x, y) == cyan
    for x in (22, 38, 55):
        assert sample(x, 24) == bg
    assert sample(25, 35) == (255, 0, 0) and sample(28, 35) == (0, 255, 0)
    assert sample(25, 40) == (0, 0, 255) and sample(28, 40) == bg
    assert sample(10, 35)[0] > sample(10, 40)[0]
    assert sample(10, 35)[2] < sample(10, 40)[2]
    r, g, b = sample(46, 35)
    assert r and g and not b


def check_text(capture, reference):
    ref = Image.open(reference).convert("L")
    text = Image.open(capture).convert("L").crop((0, 0, *ref.size))
    # White-on-black glyph coverage blends in display values (V04a), as the reference raster does: compare directly.
    assert ref.getbbox() and text.getbbox() == ref.getbbox()
    error = ImageStat.Stat(ImageChops.difference(text, ref)).sum[0] / ImageStat.Stat(ref).sum[0]
    assert error < .005, (capture, error)
    print(f"{capture}: matching ink bounds, {error:.3%} relative coverage difference")


if __name__ == "__main__":
    state, shapes, native, native_ref, one, one_ref = sys.argv[1:]
    check_state(Image.open(state).convert("RGB"))
    check_shapes(Image.open(shapes).convert("RGB"))
    check_text(native, native_ref)
    check_text(one, one_ref)
