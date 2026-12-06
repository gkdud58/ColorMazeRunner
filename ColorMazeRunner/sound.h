#pragma once

// miniaudio 기반 사운드 (sound.cpp)
bool sound_init();                                     // 프로그램 시작 시 한 번
void sound_shutdown();                                 // 프로그램 끝날 때 한 번
void sound_play(const char* path, float volume = 1.0f, float pitch = 1.0f); // 효과음 재생 (겹쳐도 OK)
void sound_play_range(const char* path, float startSec, float endSec, float volume = 1.0f); // 파일 일부 구간만 재생

// 나중에 sound_stop으로 끊을 수도 있는 효과음
struct SoundHandle { int index = -1; int generation = -1; };
SoundHandle sound_play_handle(const char* path, float volume = 1.0f, float pitch = 1.0f);
void sound_stop(SoundHandle handle); // 같은 슬롯에서 다른 소리가 재생됐으면 무시
void sound_play_bgm(const char* path, float volume = 0.5f); // 배경음 반복 재생 (이전 BGM은 멈춤)
void sound_stop_bgm();

// 배경음악 중간중간 랜덤하게 나오는 소리 (minGap~maxGap초마다 한 번)
void sound_set_random(const char* path, float minGap, float maxGap, float volume = 1.0f);
void sound_update(float dt);
