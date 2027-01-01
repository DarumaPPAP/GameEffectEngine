"""表示キーと置換引数を配布前に照合する。"""
import json
import re
from pathlib import Path


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result or not isinstance(value, str) or not value.strip():
            raise ValueError(key)
        result[key] = value
    return result


def signature(value):
    return sorted(re.findall(r"%L?[1-9][0-9]?", value))


def check(catalog, expected):
    for key in catalog.keys() | expected.keys():
        if key not in catalog or key not in expected or signature(catalog[key]) != signature(expected[key]):
            raise ValueError(key)


def verify_checks():
    for sample in ('{}', '{"Key":"%1","Key":"%1"}', '{"Key":" "}', '{"Key":"%2"}',
                   '{"Key":"%1 %2"}', '{"Key":"%L1"}', '{"Key":1}'):
        try:
            check(json.loads(sample, object_pairs_hook=unique), {"Key": "%1"})
        except ValueError:
            continue
        raise AssertionError(sample)
    check({"Key": "%2 %1"}, {"Key": "%1 %2"})


verify_checks()
editor = Path(__file__).resolve().parents[2] / "Source/Editor"
source = "\n".join(path.read_text(encoding="utf-8") for path in (editor / "Private").glob("*.cpp"))
keys = set()
for line in source.replace(",\n", ",").replace(":\n", ":").splitlines():
    if any(call in line for call in ("BindText(", "Strings.Text(", "Panel(", "Status(", "Number(\"", "ChoiceRow(\"", "AssetRow(", "Example(ESpatialPreset::")):
        keys.update(re.findall(r'"([A-Z][A-Za-z]+)"', line))
expected = {key: "" for key in keys}
expected.update(Metadata="%1 %2 %3 %4 %5", Difference="%1 %2", ApiError="%1 %2", BurstInfo="%1 %2 %3", TrackInfo="%1 %2")
for path in ("ja-JP.json", "en-US.json"):
    try:
        data = (editor / "Localization" / path).read_text(encoding="utf-8")
        check(json.loads(data, object_pairs_hook=unique), expected)
    except ValueError as error:
        raise SystemExit(f"{path}: {error}") from error
    print(path, len(expected))
