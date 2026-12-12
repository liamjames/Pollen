// Pollen host: the parameter table as JSON, for the manual (tools/manual/manual.py).
//
//   param_dump > build/manual/params.json
//
// One record per ParamId: name, page and place on it, flags, and min / max / default as the
// screen writes them (ui::FormatValue), so the manual's ranges are the firmware's own.
#include <cstdio>
#include "core/params.h"
#include "ui/format.h"

using namespace pollen;

int main()
{
    std::printf("[\n");
    for(int i = 0; i < core::kNumParams; ++i)
    {
        const auto            id = static_cast<core::ParamId>(i);
        const core::ParamDef& d  = core::Def(id);
        char lo[ui::kValueChars], hi[ui::kValueChars], df[ui::kValueChars];
        ui::FormatValue(id, d.min, lo);
        ui::FormatValue(id, d.max, hi);
        ui::FormatValue(id, d.def, df);
        std::printf("{\"id\":%d,\"name\":\"%s\",\"page\":%d,\"order\":%d,\"min\":\"%s\",\"max\":\"%s\",\"def\":\"%s\","
                    "\"unit\":%d,\"flags\":%d,\"enum\":%s,\"knob_range\":%d,\"names\":[",
                    i, d.name, static_cast<int>(d.page), d.order, lo, hi, df, static_cast<int>(d.unit), d.flags,
                    d.curve == core::Curve::kEnum ? "true" : "false", static_cast<int>(d.knob_range));
        if(d.curve == core::Curve::kEnum)
            for(int32_t r = d.min; r <= d.max; ++r)
                std::printf("%s\"%s\"", r == d.min ? "" : ",", d.names[r - d.min]);
        std::printf("]}%s\n", i + 1 < core::kNumParams ? "," : "");
    }
    std::printf("]\n");
    return 0;
}
