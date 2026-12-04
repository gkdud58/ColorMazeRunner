#include "game_framework.h"
#include "gamemode.h"

Gamemode* current_mode = nullptr;

void change_mode(Gamemode* next) {
	if (current_mode) {
		current_mode->finish();
		delete current_mode;
	}
	current_mode = next;
	current_mode->init();
}
