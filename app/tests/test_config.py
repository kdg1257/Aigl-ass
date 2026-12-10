from aiglass import config


def write(tmp_path, text):
    p = tmp_path / "aiglass.toml"
    p.write_text(text, encoding="utf-8")
    return p


def test_defaults_when_missing(tmp_path):
    cfg = config.load(tmp_path / "nope.toml")
    assert cfg.path is None
    assert cfg.section("ai")["model"] == "claude-opus-5-5"
    assert cfg.section("ai")["effort"] == "low"
    assert cfg.section("display")["mode"] == "binocular"
    assert cfg.needs_setup


def test_spec_example_and_clamps(tmp_path):
    p = write(tmp_path, '''
[wifi]
ssid = "x"
password = "y"
[ai]
anthropic_api_key = "sk-ant-api03-real"
[display]
mode = "right"
brightness = 255
[display.left]
rotate = 180
offset_x = 20
[audio]
volume = 100
''')
    cfg = config.load(p)
    assert "wifi" not in cfg.data
    assert not cfg.needs_setup
    d = cfg.section("display")
    assert d["mode"] == "right"
    assert d["brightness"] == 200          # 상한
    assert d["left"]["rotate"] == 180
    assert d["left"]["offset_x"] == 8      # ±8
    assert d["right"]["mirror"] is True    # 기본값 병합
    assert cfg.section("audio")["volume"] == 80


def test_placeholder_key_needs_setup(tmp_path):
    cfg = config.load(write(tmp_path, '[ai]\nanthropic_api_key = "sk-ant-..."\n'))
    assert cfg.needs_setup


def test_bad_values(tmp_path):
    cfg = config.load(write(tmp_path, '[display]\nmode="both"\n[ai]\neffort="turbo"\n'))
    assert cfg.section("display")["mode"] == "binocular"
    assert cfg.section("ai")["effort"] == "low"
    assert cfg.errors


def test_broken_toml(tmp_path):
    cfg = config.load(write(tmp_path, "[ai\n"))
    assert cfg.errors and cfg.section("ai")["model"] == "claude-opus-5-5"


def test_env_path(tmp_path, monkeypatch):
    p = write(tmp_path, '[audio]\nvolume = 10\n')
    monkeypatch.setenv("AIGLASS_CONFIG", str(p))
    assert config.load().section("audio")["volume"] == 10
