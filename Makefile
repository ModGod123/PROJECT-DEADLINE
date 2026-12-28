# make          -> native Linux build (build/linux/deadline)
# make windows  -> Windows build with MinGW-w64 (dist/DEADLINE/DEADLINE.exe)
CXXSRC := $(wildcard src/*.cpp)
B2 := $(wildcard third_party/box2d/src/*.c)
RL := $(addprefix third_party/raylib_src/,rcore.c rshapes.c rtextures.c rtext.c utils.c raudio.c rmodels.c rglfw.c)
INC := -Ithird_party/raylib_src -Ithird_party/box2d/include -Ithird_party/box2d/src
RLF := -DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_33 -Ithird_party/raylib_src/external/glfw/include -w
OPT := -O2
L := build/linux
W := build/win
WCC := x86_64-w64-mingw32-gcc-posix
WCXX := x86_64-w64-mingw32-g++-posix
all: $(L)/deadline
$(L)/deadline: $(CXXSRC:src/%.cpp=$(L)/%.o) $(B2:third_party/box2d/src/%.c=$(L)/b2_%.o) $(RL:third_party/raylib_src/%.c=$(L)/rl_%.o)
	g++ $^ -o $@ -lGL -lm -lpthread -ldl -lrt -lX11
$(L)/%.o: src/%.cpp src/game.h | $(L)
	g++ -std=c++17 $(OPT) -Wall -Wno-missing-field-initializers -Wno-misleading-indentation $(INC) -c $< -o $@
$(L)/b2_%.o: third_party/box2d/src/%.c | $(L)
	gcc -std=c17 -D_GNU_SOURCE $(OPT) -ffp-contract=off -w $(INC) -c $< -o $@
$(L)/rl_%.o: third_party/raylib_src/%.c | $(L)
	gcc -std=gnu99 $(OPT) -D_GLFW_X11 $(RLF) $(INC) -c $< -o $@
windows: dist/DEADLINE/DEADLINE.exe
dist/DEADLINE/DEADLINE.exe: $(CXXSRC:src/%.cpp=$(W)/%.o) $(B2:third_party/box2d/src/%.c=$(W)/b2_%.o) $(RL:third_party/raylib_src/%.c=$(W)/rl_%.o) $(W)/icon.o
	mkdir -p dist/DEADLINE
	$(WCXX) $^ -o $@ -static -mwindows -s -lopengl32 -lgdi32 -lwinmm -lshell32 -luser32
$(W)/icon.o: assets/deadline.rc assets/deadline.ico | $(W)
	x86_64-w64-mingw32-windres assets/deadline.rc $@
$(W)/%.o: src/%.cpp src/game.h | $(W)
	$(WCXX) -std=c++17 $(OPT) $(INC) -c $< -o $@
$(W)/b2_%.o: third_party/box2d/src/%.c | $(W)
	$(WCC) -std=c17 $(OPT) -ffp-contract=off -w $(INC) -c $< -o $@
$(W)/rl_%.o: third_party/raylib_src/%.c | $(W)
	$(WCC) -std=gnu99 $(OPT) $(RLF) $(INC) -c $< -o $@
$(L) $(W):
	mkdir -p $@
test: all
	@for s in 2 3 6 8; do xvfb-run -a build/linux/deadline --bot --norender --max 3000 --seed $$s 2>/dev/null | grep "CREDITS REACHED" || { echo "campaign $$s did not finish"; exit 1; }; done
clean:
	rm -rf build
.PHONY: all windows test clean
