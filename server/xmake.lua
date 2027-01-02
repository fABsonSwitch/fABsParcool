set_project("fABsParcool")
local version = "0.9.8"
set_version(version)
add_rules("mode.debug", "mode.release")
set_runtimes("MD")

option("target_type")
    set_default("server")
    set_showmenu(true)
    set_values("server")
option_end()

local sdk = os.getenv("PARCOOL_LOCAL_SDK")
if sdk then
    includes(path.join(sdk, "linkrule.lua"))
    includes(path.join(sdk, "modpacker.lua"))
else
    add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")
    add_requires("levilamina 26.60.14", {configs = {target_type = "server"}})
    add_requires("levibuildscript 0.6.1")
end

target("fABsParcool")
    local prefix = sdk and "" or "@levibuildscript/"
    add_rules(prefix .. "linkrule")
    add_rules(prefix .. "modpacker", {modName = "fABsParcool", modVersion = version, modPlatform = "server"})
    if sdk then
        includes(path.join(sdk, "server.lua"))
    else
        add_packages("levilamina")
    end
    add_defines('PARCOOL_BUILD="' .. version .. '"')
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1")
        set_exceptions("none")
        add_cxflags("/EHa", "/utf-8", "/W4", "/w44265", "/w44289", "/w44296", "/w45263", "/w44738", "/w45204")
        add_cxflags(
            "/EHs",
            "-Wno-microsoft-cast",
            "-Wno-invalid-offsetof",
            "-Wno-c++2b-extensions",
            "-Wno-microsoft-include",
            "-Wno-overloaded-virtual",
            "-Wno-ignored-qualifiers",
            "-Wno-missing-field-initializers",
            "-Wno-potentially-evaluated-expression",
            "-Wno-pragma-system-header-outside-header",
            {tools = {"clang_cl"}}
        )
        set_toolchains("clang-cl")
    end
    set_kind("shared")
    add_shflags("/PDBALTPATH:fABsParcool.pdb", {force = true})
    set_languages("c++20")
    set_symbols("debug")
    add_files("src/*.cpp", "../src/Learning.cpp", "../src/Wall.cpp", "../src/MemoryOperators.cpp")
    add_includedirs("../src")
    after_build(function(target)
        local root = os.projectdir()
        local dest = path.join(root, "bin", target:name())
        os.mkdir(dest)
        os.cp(path.join(root, "..", "fABsParcool.jpg"), path.join(dest, "fABsParcool.jpg"))
    end)
