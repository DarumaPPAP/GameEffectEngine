"""検証用の作品JSONから再生側で保持すべき参照と時間の条件を取り出す。"""
import argparse
import json
from decimal import Decimal
from pathlib import Path


def inspect(path):
    doc = json.loads(path.read_text(encoding="utf-8"), parse_float=Decimal)
    if doc["version"] != 1 or not doc["layers"]:
        raise ValueError(f"{path.name}: 形式版1の層を含む作品が必要です")
    ids = {layer["id"] for layer in doc["layers"]}
    assets = {asset["id"]: asset["kind"] for asset in doc["assets"]}
    if len(ids) != len(doc["layers"]) or len(assets) != len(doc["assets"]):
        raise ValueError(f"{path.name}: IDが重複しています")

    fps = doc["fps"]
    print(f'{path.name} fps={fps} seed={doc["seed"]} layers={len(ids)} assets={len(assets)}')
    for layer in doc["layers"]:
        shape = layer["shape"]
        emit = layer["emit"]
        surface = layer["surface"]
        source = shape.get("source", {})
        name = layer["id"]
        references = [layer.get("parent"), source.get("target"), source.get("start"), source.get("end")]
        for target in references:
            if target is not None and target not in ids:
                raise ValueError(f"{path.name} {name}: 参照先の層がありません {target}")
        textures = [surface.get("image"), surface.get("mask"), surface.get("dissolve", {}).get("noise")]
        for asset in textures:
            if asset is not None and assets.get(asset) != "image":
                raise ValueError(f"{path.name} {name}: 画像の登録が不正です {asset}")
        if shape["kind"] == "mesh" and assets.get(shape["asset"]) != "mesh":
            raise ValueError(f"{path.name} {name}: メッシュの登録が不正です")

        print(f'  {name} {shape["kind"]} {emit["mode"]} {surface["blend"]}')
        if emit["mode"] != "single":
            print("    emission", emit["space"], emit.get("count", emit.get("rate")), "period", layer.get("period"))
        if "copies" in shape:
            print("    copies", shape["copies"])
        if "facing" in shape:
            print("    facing", shape["facing"])
        if any(references):
            print("    layers", *filter(None, references))
        if source:
            print("    ribbon", source["mode"], shape["uv"], "fade", shape["fade"])
        if any(textures) or "asset" in shape:
            print("    assets", *filter(None, textures + [shape.get("asset")]))
        if "sheet" in surface:
            sheet = surface["sheet"]
            print("    sheet", sheet["start"], sheet["count"], sheet["fps"], sheet["loop"])
        for track in layer["tracks"]:
            modes = sorted({key["interpolation"] for key in track["keys"]})
            print("    track", track["property"], track["axis"], len(track["keys"]), *modes)
            if track["axis"] == "seconds":
                # 整数コマに丸める仮の変換で変化するキーを抽出。寿命比は個々の寿命に依存する。
                for key in track["keys"]:
                    frame = key["time"] * fps
                    if frame % 1:
                        print("      fractional-frame", key["id"], frame)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("documents", nargs="+", type=Path)
    for document in parser.parse_args().documents:
        inspect(document)
