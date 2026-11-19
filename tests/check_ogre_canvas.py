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


if __name__ == "__main__":
    check_state(Image.open(sys.argv[1]).convert("RGB"))
