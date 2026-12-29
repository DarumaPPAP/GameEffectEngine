#pragma once
#include "Probe.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Graphics/GraphicsEngine/interface/Query.h"
#include <array>
#include <chrono>
#include <vector>

namespace GEE::Rendering
{
    /** 検証専用の時間区間。未対応の GPU 計測は欠測として扱う。 */
    struct FMeasurement
    {
        using FClock = std::chrono::steady_clock;
        static constexpr unsigned Upload = 0;
        static constexpr unsigned Count = 1;
        static constexpr unsigned Prefix = 2;
        static constexpr unsigned Scatter = 3;
        static constexpr unsigned Draw = 4;
        std::array<Diligent::RefCntAutoPtr<Diligent::IQuery>, 5> Queries;
        std::array<std::vector<double>, 5> Gpu;
        std::vector<double> PrepareUs;
        std::vector<double> SubmitUs;
        std::vector<double> WaitUs;
        std::vector<double> TotalUs;
        std::vector<double> UploadBytes;
        bool bSupported = false;

        explicit FMeasurement(Diligent::IRenderDevice* Device);
        void Begin(Diligent::IDeviceContext* Context, unsigned Index);
        void End(Diligent::IDeviceContext* Context, unsigned Index);
        void Collect(bool bCompute, bool bRecord);
        bool Report(bool bCompute, bool bVariable, unsigned Time, unsigned Samples) const;
    };

    void PrintMetric(const char* Path, const char* Mode, unsigned Time, const char* Metric, std::vector<double> Values);

    /** 単一要因ごとの CPU 評価。作品の変換時間は含めない。 */
    bool MeasureCpu(unsigned Samples);
    bool BeginCapture();
    bool EndCapture();
}
