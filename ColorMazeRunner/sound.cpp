#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "sound.h"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
	ma_engine engine;
	bool engineReady = false;

	ma_sound bgm;
	bool bgmLoaded = false;

	//--- 효과음은 미리 몇 개 만들어 두고 돌려 쓴다 (연사해도 소리가 겹쳐서 나옴)
	const int VOICES = 24;
	ma_sound voices[VOICES];
	bool voiceLoaded[VOICES] = {};
	int voiceGeneration[VOICES] = {};  //--- 슬롯이 재사용될 때마다 올려서, sound_stop이 다른 소리를 끄는 걸 막음
	int nextVoice = 0;

	SoundHandle playInternal(const char* path, float volume, float pitch)
	{
		SoundHandle h;
		if (!engineReady) return h;

		int i = nextVoice;
		ma_sound& s = voices[i];
		if (voiceLoaded[i]) ma_sound_uninit(&s);
		voiceLoaded[i] = false;

		//--- DECODE: 파일을 메모리에 풀어 둠. 같은 파일은 엔진이 캐시해서 재사용함
		if (ma_sound_init_from_file(&engine, path, MA_SOUND_FLAG_DECODE, NULL, NULL, &s) != MA_SUCCESS) {
			printf("[sound] 파일을 못 읽음: %s\n", path);
			return h;
		}
		voiceLoaded[i] = true;
		ma_sound_set_volume(&s, volume);
		ma_sound_set_pitch(&s, pitch);
		ma_sound_start(&s);

		voiceGeneration[i]++;
		h.index = i;
		h.generation = voiceGeneration[i];

		nextVoice = (i + 1) % VOICES;
		return h;
	}
}

bool sound_init()
{
	if (ma_engine_init(NULL, &engine) != MA_SUCCESS) {
		printf("[sound] 오디오 장치를 열 수 없음\n");
		return false;
	}
	engineReady = true;
	return true;
}

void sound_shutdown()
{
	if (!engineReady) return;
	sound_stop_bgm();
	for (int i = 0; i < VOICES; i++)
		if (voiceLoaded[i]) { ma_sound_uninit(&voices[i]); voiceLoaded[i] = false; }
	ma_engine_uninit(&engine);
	engineReady = false;
}

void sound_play(const char* path, float volume, float pitch)
{
	playInternal(path, volume, pitch);
}

SoundHandle sound_play_handle(const char* path, float volume, float pitch)
{
	return playInternal(path, volume, pitch);
}

void sound_stop(SoundHandle handle)
{
	if (!engineReady || handle.index < 0) return;
	if (!voiceLoaded[handle.index] || voiceGeneration[handle.index] != handle.generation)
		return;  //--- 그 사이 슬롯이 다른 소리로 재사용됐으면 끄지 않음
	ma_sound_stop(&voices[handle.index]);
}

void sound_play_range(const char* path, float startSec, float endSec, float volume)
{
	if (!engineReady) return;

	ma_sound& s = voices[nextVoice];
	if (voiceLoaded[nextVoice]) ma_sound_uninit(&s);
	voiceLoaded[nextVoice] = false;

	if (ma_sound_init_from_file(&engine, path, MA_SOUND_FLAG_DECODE, NULL, NULL, &s) != MA_SUCCESS) {
		printf("[sound] 파일을 못 읽음: %s\n", path);
		return;
	}
	voiceLoaded[nextVoice] = true;
	ma_sound_set_volume(&s, volume);
	ma_sound_seek_to_second(&s, startSec);

	//--- 재생 중인 파일의 일부만 쓰므로, (endSec - startSec) 만큼만 재생하고 자동으로 멈추게 예약
	ma_uint32 sampleRate = ma_engine_get_sample_rate(&engine);
	ma_uint64 stopFrame = ma_engine_get_time_in_pcm_frames(&engine) + (ma_uint64)((endSec - startSec) * sampleRate);
	ma_sound_set_stop_time_in_pcm_frames(&s, stopFrame);

	ma_sound_start(&s);

	nextVoice = (nextVoice + 1) % VOICES;
}

void sound_play_bgm(const char* path, float volume)
{
	if (!engineReady) return;
	sound_stop_bgm();

	//--- STREAM: 긴 파일은 조금씩 읽어서 재생
	if (ma_sound_init_from_file(&engine, path, MA_SOUND_FLAG_STREAM, NULL, NULL, &bgm) != MA_SUCCESS) {
		printf("[sound] BGM 파일을 못 읽음: %s\n", path);
		return;
	}
	bgmLoaded = true;
	ma_sound_set_looping(&bgm, MA_TRUE);
	ma_sound_set_volume(&bgm, volume);
	ma_sound_start(&bgm);
}

namespace {
	std::string randomPath;
	float randomMin = 0.0f, randomMax = 0.0f, randomVolume = 1.0f;
	float randomTimer = -1.0f;  //--- 다음 재생까지 남은 시간 (음수면 꺼짐)

	float randomGap() {
		return randomMin + (randomMax - randomMin) * (rand() / (float)RAND_MAX);
	}
}

void sound_set_random(const char* path, float minGap, float maxGap, float volume)
{
	randomPath = path;
	randomMin = minGap;
	randomMax = maxGap;
	randomVolume = volume;
	randomTimer = randomGap();  //--- 시작하자마자 나오지 않게 첫 번째도 기다렸다가
}

void sound_update(float dt)
{
	if (randomTimer < 0.0f || randomPath.empty())
		return;
	randomTimer -= dt;
	if (randomTimer <= 0.0f) {
		sound_play(randomPath.c_str(), randomVolume);
		randomTimer = randomGap();
	}
}

void sound_stop_bgm()
{
	if (!bgmLoaded) return;
	ma_sound_uninit(&bgm);
	bgmLoaded = false;
}
