set_project("OpenHFTBench")
set_version("2.0.0")

add_rules("mode.release", "mode.debug")

set_languages("c++17")
set_targetdir("bin")
add_includedirs("include")

set_optimize("fastest")
set_strip("none")
set_symbols("debug")

add_cxflags(
    "-g3",
    "-gdwarf-4",
    "-fno-omit-frame-pointer",
    "-fvar-tracking-assignments",
    "-msse4.2",
    "-mfma",
    "-mno-avx",
    {force = true}
)

option("validation")
    set_default(true)
    set_showmenu(true)
    set_description("Enable deterministic validation output")
option_end()

option("gem5")
    set_default(false)
    set_showmenu(true)
    set_description("Also generate gem5-linked targets")
option_end()

option("gem5_root")
    set_default("")
    set_showmenu(true)
    set_description("Path to the gem5 checkout that provides m5ops headers and libm5")
option_end()

option("google_bench")
    set_default(false)
    set_showmenu(true)
    set_description("Build Google Benchmark executables")
option_end()

option("dma")
    set_default(false)
    set_showmenu(true)
    set_description("Build optional DMA producer-consumer variants")
option_end()

option("alpha_calc")
    set_default(false)
    set_showmenu(true)
    set_description("Enable the SSE alpha calculation feature")
option_end()

option("doorbell_io")
    set_default(false)
    set_showmenu(true)
    set_description("Enable the doorbell I/O simulation feature")
option_end()

option("per_event_stats")
    set_default(false)
    set_showmenu(true)
    set_description("Enable per-event profiling hooks")
option_end()

option("phase_profiling")
    set_default(false)
    set_showmenu(true)
    set_description("Enable phase-level profiling support")
option_end()

option("book_scan_depth")
    set_default("0")
    set_showmenu(true)
    set_description("Enable depth scanning with the provided top-K level count; use 0 to disable")
option_end()

local function boolopt(name)
    return has_config(name)
end

local function stringopt(name, default_value)
    local value = get_config(name)
    if value == nil or value == "" then
        return default_value
    end
    return value
end

local function merge_defines(lists)
    local result = {}
    for _, list in ipairs(lists) do
        for _, define in ipairs(list) do
            table.insert(result, define)
        end
    end
    return result
end

local function configured_gem5_root()
    local gem5_root = stringopt("gem5_root", "")
    if gem5_root == "" then
        gem5_root = os.getenv("GEM5_ROOT") or ""
    end
    return gem5_root
end

if boolopt("validation") then
    add_defines("ENABLE_VALIDATION")
end

local function common_feature_defines()
    local defines = {}

    if boolopt("alpha_calc") then
        table.insert(defines, "ENABLE_ALPHA_CALC")
    end
    if boolopt("doorbell_io") then
        table.insert(defines, "ENABLE_DOORBELL_IO")
    end
    if boolopt("per_event_stats") then
        table.insert(defines, "PER_EVENT_STATS")
    end
    if boolopt("phase_profiling") then
        table.insert(defines, "PHASE_PROFILING")
        if not boolopt("per_event_stats") then
            table.insert(defines, "PER_EVENT_STATS")
        end
    end

    local scan_depth = tonumber(stringopt("book_scan_depth", "0")) or 0
    if scan_depth > 0 then
        table.insert(defines, "ENABLE_BOOK_SCANNING")
        table.insert(defines, "BOOK_SCAN_DEPTH=" .. tostring(scan_depth))
    end

    return defines
end

local shared_feature_defines = common_feature_defines()

local function apply_common_defines(extra_defines)
    for _, define in ipairs(shared_feature_defines) do
        add_defines(define)
    end
    for _, define in ipairs(extra_defines or {}) do
        add_defines(define)
    end
end

local function apply_gem5_settings(target_name)
    local gem5_root = configured_gem5_root()
    if gem5_root == "" then
        raise("Target '%s' requires --gem5_root=<path> or GEM5_ROOT", target_name)
    end
    if not os.isdir(gem5_root) then
        raise("Configured gem5_root does not exist: %s", gem5_root)
    end

    add_defines("GEM5_SIMULATION")
    add_ldflags("-static")
    add_includedirs(path.join(gem5_root, "include"))
    add_linkdirs(path.join(gem5_root, "util/m5/build/x86/out"))
    add_links("m5")
end

local function define_binary_target(name, src, extra_defines, opts)
    opts = opts or {}

    target(name)
        set_kind("binary")
        add_files(src)
        apply_common_defines(extra_defines)

        if opts.is_dma then
            add_defines("USE_DMA_MODE")
            add_syslinks("pthread")
        end

        if opts.is_gem5 then
            apply_gem5_settings(name)
        end
end

local function define_google_target(name, src, extra_defines)
    target(name)
        set_kind("binary")
        add_files(src)
        apply_common_defines(extra_defines)
        add_syslinks("benchmark", "pthread")
end

local platforms = {
    {suffix = "native", is_gem5 = false},
}

if boolopt("gem5") then
    table.insert(platforms, {suffix = "gem5", is_gem5 = true})
end

local lob_impls = {
    {name = "hashMap", defines = {}},
    {name = "linkedList", defines = {"LOB_IMPL_LINKED_LIST"}},
}

local addressing_modes = {
    {name = "linear", defines = {}},
    {name = "ring", defines = {"USE_RING_BUFFER"}},
}

for _, lob in ipairs(lob_impls) do
    for _, platform in ipairs(platforms) do
        define_binary_target(
            "lob_" .. lob.name .. "_" .. platform.suffix,
            "src/lob/main.cpp",
            lob.defines,
            {is_gem5 = platform.is_gem5}
        )
    end
end

for _, mode in ipairs(addressing_modes) do
    for _, platform in ipairs(platforms) do
        define_binary_target(
            "strategy_" .. mode.name .. "_" .. platform.suffix,
            "src/strategy/main.cpp",
            mode.defines,
            {is_gem5 = platform.is_gem5}
        )

        if boolopt("dma") then
            -- Baseline
            define_binary_target(
                "strategy_" .. mode.name .. "_dma_baseline_" .. platform.suffix,
                "src/strategy/main.cpp",
                mode.defines,
                {is_gem5 = platform.is_gem5, is_dma = true}
            )
            -- Alpha-enabled
            define_binary_target(
                "strategy_" .. mode.name .. "_dma_alpha_" .. platform.suffix,
                "src/strategy/main.cpp",
                merge_defines({mode.defines, {"ENABLE_ALPHA_CALC"}}),
                {is_gem5 = platform.is_gem5, is_dma = true}
            )
            -- Doorbell-enabled
            define_binary_target(
                "strategy_" .. mode.name .. "_dma_doorbell_" .. platform.suffix,
                "src/strategy/main.cpp",
                merge_defines({mode.defines, {"ENABLE_DOORBELL_IO"}}),
                {is_gem5 = platform.is_gem5, is_dma = true}
            )
            -- Full (Alpha + Doorbell)
            define_binary_target(
                "strategy_" .. mode.name .. "_dma_full_" .. platform.suffix,
                "src/strategy/main.cpp",
                merge_defines({mode.defines, {"ENABLE_ALPHA_CALC", "ENABLE_DOORBELL_IO"}}),
                {is_gem5 = platform.is_gem5, is_dma = true}
            )
        end
    end
end

for _, lob in ipairs(lob_impls) do
    for _, mode in ipairs(addressing_modes) do
        local pipeline_defines = merge_defines({lob.defines, mode.defines})
        for _, platform in ipairs(platforms) do
            define_binary_target(
                "pipeline_" .. lob.name .. "_" .. mode.name .. "_" .. platform.suffix,
                "src/pipeline/main.cpp",
                pipeline_defines,
                {is_gem5 = platform.is_gem5}
            )

            if boolopt("dma") then
                define_binary_target(
                    "pipeline_" .. lob.name .. "_" .. mode.name .. "_dma_" .. platform.suffix,
                    "src/pipeline/main.cpp",
                    pipeline_defines,
                    {is_gem5 = platform.is_gem5, is_dma = true}
                )
            end
        end
    end
end

if boolopt("google_bench") then
    define_google_target("lob_throughput_google", "src/lob/bench_throughput.cpp", {})
    define_google_target("lob_latency_google", "src/lob/bench_latency.cpp", {})
    define_google_target("strategy_google", "src/strategy/bench.cpp", {})
    define_google_target("pipeline_google", "src/pipeline/bench.cpp", {})
end
