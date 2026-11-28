CXX ?= c++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../tests/stubs -I..

PET_TEST_OBJS = build/pet_tests.o build/pet.o build/species_chirp.o build/thumb_format.o build/audio_stub.o
BATTLE_TEST_OBJS = build/battle_tests.o build/battle.o

.PHONY: test web-test clean

test: build/pet_tests build/battle_tests build/idle_tests build/settings_tests build/minigame_tests build/help_tests build/sfx_tests build/scene_tests build/adventure_tests web-test
	./build/pet_tests
	./build/battle_tests
	./build/idle_tests
	./build/settings_tests
	./build/minigame_tests
	./build/help_tests
	./build/sfx_tests
	./build/scene_tests
	./build/adventure_tests

web-test:
	node web_serial_tests.mjs

build:
	mkdir -p build

build/pet_tests: $(PET_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(PET_TEST_OBJS) -o $@

build/pet_tests.o: pet_tests.cpp ../pet.h ../dex.h | build
	$(CXX) $(CXXFLAGS) -c pet_tests.cpp -o $@

build/pet.o: ../pet.cpp ../pet.h ../dex.h ../audio.h | build
	$(CXX) $(CXXFLAGS) -c ../pet.cpp -o $@

build/species_chirp.o: ../species_chirp.cpp ../species_chirp.h ../dex.h | build
	$(CXX) $(CXXFLAGS) -c ../species_chirp.cpp -o $@

build/thumb_format.o: ../thumb_format.cpp ../thumb_format.h | build
	$(CXX) $(CXXFLAGS) -c ../thumb_format.cpp -o $@

build/audio_stub.o: audio_stub.cpp ../audio.h | build
	$(CXX) $(CXXFLAGS) -c audio_stub.cpp -o $@

build/battle_tests: $(BATTLE_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(BATTLE_TEST_OBJS) -o $@

build/battle_tests.o: battle_tests.cpp ../battle.h | build
	$(CXX) $(CXXFLAGS) -c battle_tests.cpp -o $@

build/battle.o: ../battle.cpp ../battle.h | build
	$(CXX) $(CXXFLAGS) -c ../battle.cpp -o $@

build/idle_tests: build/idle_tests.o
	$(CXX) $(CXXFLAGS) build/idle_tests.o -o $@

build/idle_tests.o: idle_tests.cpp ../idlepick.h ../pmd_scale.h | build
	$(CXX) $(CXXFLAGS) -c idle_tests.cpp -o $@

build/settings_tests: build/settings_tests.o
	$(CXX) $(CXXFLAGS) build/settings_tests.o -o $@

build/settings_tests.o: settings_tests.cpp ../settings_ui.h ../nav_ui.h ../audio.h | build
	$(CXX) $(CXXFLAGS) -c settings_tests.cpp -o $@

build/scene_tests: build/scene_tests.o
	$(CXX) $(CXXFLAGS) build/scene_tests.o -o $@

build/scene_tests.o: scene_tests.cpp ../scene_residents.h ../dex.h ../pet.h | build
	$(CXX) $(CXXFLAGS) -c scene_tests.cpp -o $@

build/minigame_tests: build/minigame_tests.o build/i18n.o
	$(CXX) $(CXXFLAGS) build/minigame_tests.o build/i18n.o -o $@

build/minigame_tests.o: minigame_tests.cpp ../lanes.h ../fishing.h ../tilt.h ../rhythm.h ../games_ui.h ../settings_ui.h ../i18n.h | build
	$(CXX) $(CXXFLAGS) -c minigame_tests.cpp -o $@

build/help_tests: build/help_tests.o build/i18n.o
	$(CXX) $(CXXFLAGS) build/help_tests.o build/i18n.o -o $@

build/help_tests.o: help_tests.cpp ../help_guide.h ../i18n.h ../nav_ui.h ../pet.h | build
	$(CXX) $(CXXFLAGS) -c help_tests.cpp -o $@

build/sfx_tests: build/sfx_tests.o
	$(CXX) $(CXXFLAGS) build/sfx_tests.o -o $@

build/sfx_tests.o: sfx_tests.cpp ../sfx_synth.h ../settings_ui.h ../audio.h | build
	$(CXX) $(CXXFLAGS) -c sfx_tests.cpp -o $@

build/adventure_tests: build/adventure_tests.o build/pet.o build/species_chirp.o build/thumb_format.o build/audio_stub.o build/i18n.o
	$(CXX) $(CXXFLAGS) build/adventure_tests.o build/pet.o build/species_chirp.o build/thumb_format.o build/audio_stub.o build/i18n.o -o $@

build/adventure_tests.o: adventure_tests.cpp ../adventure_ui.h ../nav_ui.h ../pet.h ../i18n.h | build
	$(CXX) $(CXXFLAGS) -c adventure_tests.cpp -o $@

build/i18n.o: ../i18n.cpp ../i18n.h ../dex.h ../pet.h | build
	$(CXX) $(CXXFLAGS) -Wno-error=extra -c ../i18n.cpp -o $@

clean:
	rm -rf build
