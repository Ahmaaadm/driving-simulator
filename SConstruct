#!/usr/bin/env python

# Builds the C++ GDExtension into game/bin/.
# Usage:  scons                      (debug build, used by the editor)
#         scons target=template_release
#         scons compiledb=yes        (also writes compile_commands.json for your code editor)

env = SConscript("godot-cpp/SConstruct", {"api_version": "4.7"})

env.Append(CPPPATH=["src/"])
# Extra compiler flags for one-off builds, e.g. scons extra_ccflags="-Wall -Wextra"
env.Append(CCFLAGS=ARGUMENTS.get("extra_ccflags", "").split())
sources = Glob("src/*.cpp") + Glob("src/*/*.cpp")

library = env.SharedLibrary(
    "game/bin/libdrivingsim{}{}".format(env["suffix"], env["SHLIBSUFFIX"]),
    source=sources,
)

env.NoCache(library)
Default(library)
