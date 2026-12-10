from PIL import Image, ImageDraw

from aiglass.hal.display import MockDisplay, eyes_for_mode, to_mono, transform_for_eye


def dot_img():
    img = Image.new("1", (128, 64), 0)
    img.putpixel((0, 0), 1)
    return img


def test_mirror_and_rotate():
    img = dot_img()
    assert transform_for_eye(img, {"mirror": True}).getpixel((127, 0))
    assert transform_for_eye(img, {"mirror": False, "rotate": 180}).getpixel((127, 63))
    assert transform_for_eye(img, {"mirror": True, "rotate": 180}).getpixel((0, 63))


def test_offset():
    out = transform_for_eye(dot_img(), {"mirror": False, "offset_x": 3, "offset_y": 2})
    assert out.getpixel((3, 2)) and out.getpixel((0, 0)) == 0


def test_modes():
    assert eyes_for_mode("binocular") == ("left", "right")
    assert eyes_for_mode("right") == ("right",)
    assert eyes_for_mode("left") == ("left",)


def test_to_mono_threshold_and_resize():
    img = Image.new("L", (256, 128), 100)
    ImageDraw.Draw(img).rectangle((0, 0, 50, 50), fill=200)
    m = to_mono(img)
    assert m.mode == "1" and m.size == (128, 64)
    assert m.getpixel((5, 5)) and m.getpixel((100, 50)) == 0


def test_mock_display(tmp_path):
    cfg = {"mode": "binocular", "brightness": 250,
           "left": {"mirror": True}, "right": {"mirror": False, "offset_x": 1}}
    d = MockDisplay(cfg, out_dir=tmp_path)
    assert d.brightness == 200
    d.show(dot_img())
    assert (tmp_path / "display.png").exists()
    assert d.frames["left"].getpixel((127, 0))
    assert d.frames["right"].getpixel((1, 0))
    d.set_brightness(999)
    assert d.brightness == 200
    d.off()
    assert not d.is_on


def test_single_eye(tmp_path):
    d = MockDisplay({"mode": "right", "right": {}}, out_dir=tmp_path)
    d.show(dot_img())
    assert list(d.frames) == ["right"]
