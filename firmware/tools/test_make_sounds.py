import numpy as np
import pytest
import soundfile as sf

import make_sounds

REQUIRED = ["horn", "engine_start", "engine_idle", "engine_drive", "siren", "beeper", "sleepy"]


def write_all(src, **overrides):
    t = np.arange(44100) / 44100
    tone = 0.5 * np.cos(2 * np.pi * 440 * t)
    for name in REQUIRED:
        sf.write(str(src / f"{name}.wav"), overrides.get(name, tone), 44100, subtype="PCM_16")


def read_pcm(path):
    return np.frombuffer(path.read_bytes(), dtype="<i2")


def test_resamples_and_downmixes(tmp_path):
    src, out = tmp_path / "s", tmp_path / "o"
    src.mkdir()
    t = np.arange(44100) / 44100
    stereo = np.stack([np.cos(2 * np.pi * 440 * t)] * 2, 1)
    write_all(src, horn=stereo)
    make_sounds.main([str(src), str(out)])
    assert len(read_pcm(out / "horn.pcm")) == 22050


def test_peak_is_minus_1_dbfs(tmp_path):
    src, out = tmp_path / "s", tmp_path / "o"
    src.mkdir()
    write_all(src)
    make_sounds.main([str(src), str(out)])
    peak = int(np.max(np.abs(read_pcm(out / "horn.pcm").astype(int))))
    assert abs(peak - round(32767 * 10 ** (-1 / 20))) <= 1


def test_trims_silence_but_not_loops(tmp_path):
    src, out = tmp_path / "s", tmp_path / "o"
    src.mkdir()
    t = np.arange(22050) / 44100
    sig = np.concatenate([np.zeros(22050), 0.5 * np.cos(2 * np.pi * 440 * t)])
    write_all(src, horn=sig, engine_idle=sig, engine_start=sig)
    make_sounds.main([str(src), str(out)])
    assert abs(len(read_pcm(out / "horn.pcm")) - 11025) < 400
    assert len(read_pcm(out / "engine_idle.pcm")) == 22050
    assert len(read_pcm(out / "engine_start.pcm")) == 22050  # ruling R3


def test_missing_required_sound_fails(tmp_path):
    src, out = tmp_path / "s", tmp_path / "o"
    src.mkdir()
    write_all(src)
    (src / "siren.wav").unlink()
    with pytest.raises(SystemExit) as e:
        make_sounds.main([str(src), str(out)])
    assert "siren" in str(e.value)


@pytest.mark.parametrize("name", ["engine_idle", "engine_drive"])
def test_shipped_loops_are_seamless(name):
    """Committed PCM: wrap-around jump must not exceed a typical sample step."""
    from pathlib import Path
    p = Path(__file__).parents[1] / "components/sounds/pcm" / f"{name}.pcm"
    if not p.exists():
        pytest.skip("pcm not generated yet")
    x = read_pcm(p).astype(float)
    steps = np.abs(np.diff(x))
    jump = abs(x[0] - x[-1])
    assert jump <= np.percentile(steps, 90), (jump, np.percentile(steps, 90))


def test_blobs_are_multiple_of_four_bytes(tmp_path):
    src, out = tmp_path / "s", tmp_path / "o"
    src.mkdir()
    t = np.arange(1001) / 44100
    write_all(src, horn=0.5 * np.cos(2 * np.pi * 440 * t))
    make_sounds.main([str(src), str(out)])
    for f in out.glob("*.pcm"):
        assert f.stat().st_size % 4 == 0, f


def test_shipped_blobs_are_multiple_of_four_bytes():
    from pathlib import Path
    for p in (Path(__file__).parents[1] / "components/sounds/pcm").glob("*.pcm"):
        assert p.stat().st_size % 4 == 0, p


def test_one_shot_edges_are_above_trim_threshold(tmp_path):
    src, out = tmp_path / "s", tmp_path / "o"
    src.mkdir()
    t = np.arange(22050) / 44100
    sig = np.concatenate([np.zeros(5000), 0.5 * np.cos(2 * np.pi * 440 * t), np.zeros(5000)])
    write_all(src, horn=sig, siren=sig, beeper=sig, sleepy=sig)
    make_sounds.main([str(src), str(out)])
    floor = 32767 * 10 ** (-50 / 20)
    for name in ("horn", "siren", "beeper", "sleepy"):
        x = read_pcm(out / f"{name}.pcm").astype(int)
        assert abs(x[0]) >= floor and abs(x[-1]) >= floor, name
