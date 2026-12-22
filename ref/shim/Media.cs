// Music and sound stand-ins for the FNA reference build. Every music and sound-effect call is logged
// per frame so the reference and the C port can be compared event for event. In --test runs nothing
// is heard; interactive runs play the sound effects through FNA (music stays silent: FNA can't
// decode the game's WMA songs).
//
// Music clock: a song's position advances 1/60 s per game update while playing (songs play in real
// time; the game's own clock is 16 ms per update), counted after the game's Update; the song stops
// (State Stopped) on the update where the position reaches its duration (from the song's .xnb).
// Play() switches to Playing at once [guess: on the Xbox the change may arrive a frame later; the
// game's sm_bMusicQueued flag covers either].
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Runtime.CompilerServices;
using Microsoft.Xna.Framework.Audio;
using Microsoft.Xna.Framework.Content;
using Microsoft.Xna.Framework.Media;

namespace BabyMaker.Ref
{
	public static class RefMediaPlayer
	{
		static float volume = 1f;
		static Song song;
		static long positionTicks;

		public static MediaState State { get; private set; } = MediaState.Stopped;
		public static bool IsRepeating { get; set; }

		public static float Volume
		{
			get => volume;
			set => volume = Math.Clamp(value, 0f, 1f);
		}

		public static void Play(Song s)
		{
			song = s; positionTicks = 0; State = MediaState.Playing;
			RefCore.Event("song-play " + s.Name);
		}

		public static void Pause()
		{
			if (State != MediaState.Playing) return;
			State = MediaState.Paused; RefCore.Event("song-pause");
		}

		public static void Resume()
		{
			if (State != MediaState.Paused) return;
			State = MediaState.Playing; RefCore.Event("song-resume");
		}

		public static void Stop() { State = MediaState.Stopped; positionTicks = 0; RefCore.Event("song-stop"); }

		public static string StateText() =>
			$"{(song == null ? "-" : song.Name)},{(int)State},{positionTicks / TimeSpan.TicksPerMillisecond},{BitConverter.SingleToInt32Bits(volume):x8}";

		// Called once per game update, after the game's own Update. Music plays in real time: 1/60 s
		// per update (166,667 ticks), not the game's 16 ms clock.
		public static void Tick()
		{
			if (State != MediaState.Playing) return;
			positionTicks += 166667;
			if (positionTicks >= DurationTicks(song))
			{
				positionTicks = 0;
				if (!IsRepeating) { State = MediaState.Stopped; RefCore.Event("song-end"); }
			}
		}

		// FNA reads a 3.1 Song's duration one byte early (3.1 writes it as an object: a 1-byte reader
		// index, then the int), giving (ms << 8) | 2. Songs are far shorter than 2^24 ms, so >> 8 is
		// exact [verified: 114,729 and 230,948 ms, as ffprobe measures the .wma files].
		static long DurationTicks(Song s) => ((long)s.Duration.TotalMilliseconds >> 8) * TimeSpan.TicksPerMillisecond;
	}

	public static class RefAudio
	{
		static readonly ConditionalWeakTable<SoundEffect, string> names = new();

		public static SoundEffect Load(ContentManager content, string name)
		{
			var e = content.Load<SoundEffect>(name);
			names.AddOrUpdate(e, name);
			return e;
		}

		public static bool Play(SoundEffect effect, float volume, float pitch, float pan)
		{
			names.TryGetValue(effect, out string n);
			RefCore.Event(string.Create(CultureInfo.InvariantCulture,
				$"sfx {n} v={BitConverter.SingleToInt32Bits(volume):x8} p={BitConverter.SingleToInt32Bits(pitch):x8} m={BitConverter.SingleToInt32Bits(SoundEffect.MasterVolume):x8}"));
			return RefCore.Test || effect.Play(volume, pitch, pan);
		}
	}
}
