#pragma once

struct Gamemode;

extern Gamemode* current_mode;

void change_mode(Gamemode* newmode);