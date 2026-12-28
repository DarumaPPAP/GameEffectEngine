#pragma once
#include <optional>
#include <sstream>
#include <string>

#if defined(_MSC_VER) && (_MSC_FULL_VER < 195237029 || _MSVC_LANG <= 202002L)
#error Check the MSVC version and C++23 mode
#endif

// 1層、1件の履歴に限った検証用データ。製品の保存形式には使わない。
struct Layer {
    int count = 128;
    int size = 10;
    unsigned color = 0x95d7ff;
    bool operator==(const Layer&) const = default;
};

struct Session {
    Layer layer;
    std::optional<Layer> previous;
    std::optional<Layer> next;
    bool locked = false;

    bool apply(Layer value) {
        if (locked || value.count < 0 || value.size <= 0 || value == layer) return false;
        previous = layer;
        layer = value;
        next.reset();
        return true;
    }

    bool verify() {
        if (layer != Layer{64, 10, 0x95d7ff} || previous != Layer{}) return false;
        next = layer;
        layer = *previous;
        previous.reset();
        if (layer != Layer{}) return false;
        if (!apply(*next)) return false;
        locked = true;
        if (apply(Layer{}) || layer.count != 64) return false;
        locked = false;
        if (!apply({64, 20, 0xffcc55})) return false;
        std::stringstream data;
        data << layer.count << ' ' << layer.size << ' ' << layer.color;
        Layer restored;
        return (data >> restored.count >> restored.size >> restored.color) && restored == layer;
    }
};
