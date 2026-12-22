// MusicPlayer/Mp3MusicPlayer.cs over XNA's MediaPlayer (engine.c). The game never uses the
// song-list Initialize, so only the single-file path is here.
#include "game1.h"

#include <stdio.h>
#include <string.h>

static Song *sm_song;
static bool sm_bFadeIn, sm_bFadeOut, sm_bMusicQueued, sm_shouldReplay, m_bPaused, m_bGuidePause;
static char sm_filePlaying[160];
static bool has_file;
static float maxVol = 0.7f;
static int m_iFlip;
static float m_fFadeTime = 1.0f;

float mmp_volume(void) { return maxVol; }

void mmp_set_volume(float v)
{
	maxVol = v;
	if (!sm_bFadeIn && !sm_bFadeOut) mp_set_volume(maxVol);
}

static void mmp_play(float volume)
{
	mp_set_volume(volume);
	sm_bFadeOut = false;
	mp_play(sm_song);
	sm_bMusicQueued = true;
	mp_is_repeating = false;
}

void mmp_initialize(const char *file, bool should_replay, bool force_replay)
{
	m_iFlip = 0;
	sm_shouldReplay = should_replay;   // InitInternal
	if (!has_file || strcmp(sm_filePlaying, file) || force_replay) {
		snprintf(sm_filePlaying, sizeof sm_filePlaying, "%s", file);
		has_file = true;
		sm_song = song_load(file);
		mmp_play(maxVol);
	} else if (mp_volume() == 0.0f) {
		mmp_play(maxVol);
	}
	sm_bFadeIn = sm_bFadeOut = m_bPaused = m_bGuidePause = false;
}

void mmp_update(const TimeTracker *t, bool guide_visible)
{
	m_iFlip++;
	if (m_iFlip > 60) {
		m_iFlip -= 60;
		int state = mp_state();
		if (guide_visible) {
			if (!m_bPaused && state == MEDIA_PLAYING) { mp_pause(); m_bGuidePause = true; }
		} else if (m_bGuidePause) {
			mp_resume();
			m_bGuidePause = false;
		}
		if (sm_song && !sm_bMusicQueued && sm_shouldReplay && state == MEDIA_STOPPED) mmp_play(mp_volume());
		else if (state == MEDIA_PLAYING) sm_bMusicQueued = false;
	}
	if (sm_bFadeIn) {
		mp_set_volume(mp_volume() + t->m_fFractionOfSec / m_fFadeTime);
		if (mp_volume() >= maxVol) { mp_set_volume(maxVol); sm_bFadeIn = false; }
	}
	if (sm_bFadeOut) {
		mp_set_volume(mp_volume() - t->m_fFractionOfSec / m_fFadeTime);
		if (mp_volume() <= 0.0f) { mp_set_volume(0.0f); sm_bFadeOut = false; }
	}
}

void mmp_pause(void) { mp_pause(); m_bPaused = true; }
void mmp_unpause(void) { mp_resume(); m_bPaused = false; }

void mmp_fade_out(float t)
{
	m_fFadeTime = t;
	sm_bFadeIn = false;
	sm_bFadeOut = true;
}

void mmp_fade_in(float t)
{
	m_fFadeTime = t;
	mp_set_volume(0.0f);
	sm_bFadeIn = true;
	sm_bFadeOut = false;
}
