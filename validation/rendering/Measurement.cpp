#include "Measurement.h"
#include "Simulation.h"
#include <algorithm>
#include <cstdio>
#include <utility>
#ifdef GEE_RENDERDOC
#include <Windows.h>
#include <renderdoc_app.h>
#endif

namespace GEE::Rendering
{
    using namespace Diligent;

    void PrintMetric(const char* Path, const char* Mode, unsigned Time, const char* Metric,
                   std::vector<double> Values)
    {
        if (Values.empty())
        {
            return;
        }
        std::ranges::sort(Values);
        const auto N = Values.size();
        std::printf("metric,%s,%s,%u,%s,%zu,%.4f,%.4f\n", Path, Mode, Time, Metric,
                    N, Values[N / 2], Values[(N * 95 + 99) / 100 - 1]);
    }

    namespace
    {
#ifdef GEE_RENDERDOC
        RENDERDOC_API_1_1_2* Capture = nullptr;
#endif
    }

    bool BeginCapture()
    {
#ifdef GEE_RENDERDOC
        const HMODULE Module = GetModuleHandleW(L"renderdoc.dll");
        if (Module)
        {
            const auto GetApi = reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(Module, "RENDERDOC_GetAPI"));
            if (GetApi && GetApi(eRENDERDOC_API_Version_1_1_2, reinterpret_cast<void**>(&Capture)) == 1)
            {
                Capture->StartFrameCapture(nullptr, nullptr);
                return Capture->IsFrameCapturing() != 0;
            }
        }
#endif
        std::puts("Capture requires RenderDoc and a capture-enabled build");
        return false;
    }

    bool EndCapture()
    {
#ifdef GEE_RENDERDOC
        return Capture && Capture->EndFrameCapture(nullptr, nullptr) != 0;
#else
        return false;
#endif
    }

    FMeasurement::FMeasurement(IRenderDevice* Device)
    {
        if (Device->GetDeviceInfo().Features.DurationQueries != DEVICE_FEATURE_STATE_ENABLED)
        {
            return;
        }
        for (auto& Query : Queries)
        {
            Device->CreateQuery(QueryDesc{QUERY_TYPE_DURATION}, &Query);
            if (!Query)
            {
                return;
            }
        }
        bSupported = true;
    }

    void FMeasurement::Begin(IDeviceContext* Context, unsigned Index)
    {
        if (bSupported)
        {
            Context->BeginQuery(Queries[Index]);
        }
    }

    void FMeasurement::End(IDeviceContext* Context, unsigned Index)
    {
        if (bSupported)
        {
            Context->EndQuery(Queries[Index]);
        }
    }

    void FMeasurement::Collect(bool bCompute, bool bRecord)
    {
        if (!bSupported)
        {
            return;
        }
        for (unsigned I = 0; I < Queries.size(); ++I)
        {
            if (!bCompute && I != Upload && I != Draw)
            {
                continue;
            }
            QueryDataDuration Data;
            if (!Queries[I]->GetData(&Data, sizeof(Data)) || !Data.Frequency)
            {
                bSupported = false;
                return;
            }
            if (bRecord)
            {
                Gpu[I].push_back(1e6 * double(Data.Duration) / double(Data.Frequency));
            }
        }
    }

    bool FMeasurement::Report(bool bCompute, bool bVariable, unsigned Time, unsigned Samples) const
    {
        const char* Path = bCompute ? "compute" : "cpu-upload";
        const char* Mode = bVariable ? "variable" : "fixed";
        PrintMetric(Path, Mode, Time, "prepare_us", PrepareUs);
        PrintMetric(Path, Mode, Time, "submit_us", SubmitUs);
        PrintMetric(Path, Mode, Time, "wait_us", WaitUs);
        PrintMetric(Path, Mode, Time, "total_us", TotalUs);
        PrintMetric(Path, Mode, Time, "bytes", UploadBytes);
        constexpr const char* Names[] = {"gpu_upload_us", "gpu_count_us", "gpu_prefix_us", "gpu_scatter_us", "gpu_draw_us"};
        for (unsigned I = 0; I < Gpu.size(); ++I)
        {
            if (bCompute || I == Upload || I == Draw)
            {
                if (!bSupported || Gpu[I].size() != Samples)
                {
                    std::printf("missing_gpu_timing=%s,%s,%u,%s\n", Path, Mode, Time, Names[I]);
                    return false;
                }
                PrintMetric(Path, Mode, Time, Names[I], Gpu[I]);
            }
        }
        return true;
    }
}
