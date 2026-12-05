#pragma once

//--- miniaudio 기반 사운드 (sound.cpp)
bool sound_init();                                     //--- 프로그램 시작 시 한 번
void sound_shutdown();                                 //--- 프로그램 끝날 때 한 번
void sound_play(const char* path, float volume = 1.0f); //--- 효과음 한 번 재생 (여러 개 겹쳐도 OK)
void sound_play_bgm(const char* path, float volume = 0.5f); //--- 배경음 반복 재생 (이전 BGM은 멈춤)
void sound_stop_bgm();
