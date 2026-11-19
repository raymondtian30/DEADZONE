"""Check the top-down RGBA output of the native Metal Canvas diagnostics."""
import sys
from PIL import Image, ImageChops


def check_state(image):
    assert image.width % 1200 == 0
    dpi = image.width // 1200
    background = image.getpixel((0, 0))
    difference = ImageChops.difference(image, Image.new("RGB", image.size, background))
    assert difference.getbbox() == tuple(v * dpi for v in (60, 50, 80, 80))
    # Half-opacity red over the compositor clear color on an sRGB drawable.
    assert all(abs(a - b) <= 1 for a, b in zip(image.getpixel((75*dpi, 60*dpi)), (196, 77, 87)))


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


if __name__ == "__main__":
    for check, path in zip((check_state, check_shapes), sys.argv[1:]):
        check(Image.open(path).convert("RGB"))
