// Reference harness: scripted input, deterministic clocks, per-frame state + draw hashes, shots.
// The C port implements the same route format and the same dump lines (DESIGN.md "Lockstep").
//
//   babymaker-ref --game DIR [--test] [--route FILE] [--frames N] [--seed N] [--dump FILE]
//                 [--fields FILE] [--hash-draw] [--drawlog FILE] [--shot FRAME FILE]... [--save DIR]
//                 [--name PROFILE] [--avatar male|female] [--widescreen 0|1]
//
// DIR holds the game's Content folder (the unpacked 584E07D1 folder).
// Route lines:  "<frame> <buttons>"  held from that game update on ("-" = nothing held);
//               buttons: A B X Y Start Back LB RB LS RS Up Down Left Right
//                        LX=<f> LY=<f> RX=<f> RY=<f> LT=<f> RT=<f>
//               "unplug <frame>" / "plug <frame>": pad one disconnected / connected from that update.
// Fields file: one path per line, printed in order on each state line (see StateLine below).
using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Text;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;
using Microsoft.Xna.Framework.Input;
using static BabyMaker.Ref.RefCore;

namespace BabyMaker.Ref
{
	public static class RefProgram
	{
		static void Main(string[] args)
		{
			int pc = Array.IndexOf(args, "--physcheck");
			if (pc >= 0) { PhysCheck.Run(args[pc + 1]); return; }
			RefHarness.ParseArgs(args);
			using var game = new RefGame();
			game.Content.RootDirectory = Path.Combine(GameDir, "Content");
			if (Test)
			{
				// One update per draw, as fast as the machine goes: the game's clock is fixed at
				// 16 ms per update (TimeTracker reads ElapsedGameTime.Milliseconds), so the result
				// doesn't depend on speed. GameTime is forced to 16.667 ms per update below.
				game.IsFixedTimeStep = false;
				var gdm = (GraphicsDeviceManager)game.Services.GetService(typeof(IGraphicsDeviceManager));
				gdm.SynchronizeWithVerticalRetrace = false;
			}
			game.Components.Add(new RefHarness(game));
			game.Run();
		}
	}

	// The game, drawn into a 1280x720 target in test runs (the off-screen GL surface stays at FNA's
	// default 800x480; same fix as our other XNA port), then copied to the window, and read back
	// for hashes and shots.
	public class RefGame : BabyMaker.Game1
	{
		RenderTarget2D target;
		SpriteBatch blit;

		protected override bool BeginDraw()
		{
			if (Test)
			{
				target ??= new RenderTarget2D(GraphicsDevice, 1280, 720);
				GraphicsDevice.SetRenderTarget(target);
			}
			return base.BeginDraw();
		}

		protected override void EndDraw()
		{
			if (Test)
			{
				GraphicsDevice.SetRenderTarget(null);
				RefHarness.AfterDraw(target);
				blit ??= new SpriteBatch(GraphicsDevice);
				blit.Begin(SpriteSortMode.Deferred, BlendState.Opaque);
				blit.Draw(target, GraphicsDevice.Viewport.Bounds, Color.White);
				blit.End();
			}
			else RefHarness.AfterDraw(null);
			base.EndDraw();
		}
	}

	public class RefHarness : DrawableGameComponent
	{
		public static RefHarness Instance;

		static string routePath, dumpPath, fieldsPath;
		static int maxFrames = -1;
		static bool hashDraw;
		static StreamWriter drawLog;
		static readonly SortedDictionary<int, List<string>> shots = new();
		static readonly List<(int frame, GamePadState pad)> padSteps = new();
		static readonly List<(int frame, bool connected)> plugSteps = new();
		static readonly List<string> fieldPaths = new();
		static int frame;
		static readonly List<string> texInfo = new();
		static readonly HashSet<int> drawListFrames = new();
		static bool texHash;
		static string texPng;

		static uint Fnv(uint h, byte[] d)
		{
			if (h == 0) h = 2166136261;
			foreach (byte b in d) { h ^= b; h *= 16777619; }
			return h;
		}

		// --texhash: every texture and font sheet under Content as FNA loads it: size, format, levels,
		// FNV-1a of all levels' bytes (the same hash tools/assetcheck.c prints for the C loader).
		void PrintTexHashes()
		{
			string root = game.Content.RootDirectory;
			var files = new List<string>(Directory.GetFiles(root, "*.xnb", SearchOption.AllDirectories));
			files.Sort(StringComparer.Ordinal);
			foreach (string f in files)
			{
				string asset = Path.GetRelativePath(root, f);
				asset = asset.Substring(0, asset.Length - 4).Replace('\\', '/');
				Texture2D tex = null; string kind = "tex";
				try { tex = game.Content.Load<Texture2D>(asset); }
				catch (Exception) { try { tex = (Texture2D)typeof(SpriteFont).GetField("textureValue", BindingFlags.NonPublic | BindingFlags.Instance).GetValue(game.Content.Load<SpriteFont>(asset)); kind = "font"; } catch (Exception) { } }
				if (tex == null) continue;
				uint h = 0;
				if (tex.Format == SurfaceFormat.Dxt1 || tex.Format == SurfaceFormat.Dxt3 || tex.Format == SurfaceFormat.Dxt5)
				{
					// FNA3D can't read compressed textures back; these are checked by frame hashes instead.
					Console.WriteLine($"texhash {kind} {asset} {tex.Width}x{tex.Height} {tex.Format} levels={tex.LevelCount} hash=skip");
					continue;
				}
				for (int l = 0; l < tex.LevelCount; l++)
				{
					int w = Math.Max(1, tex.Width >> l), hh = Math.Max(1, tex.Height >> l);
					bool dxt = tex.Format == SurfaceFormat.Dxt1 || tex.Format == SurfaceFormat.Dxt3 || tex.Format == SurfaceFormat.Dxt5;
					int bytes = dxt ? ((w + 3) / 4) * ((hh + 3) / 4) * (tex.Format == SurfaceFormat.Dxt1 ? 8 : 16) : w * hh * 4;
					var data = new byte[bytes];
					tex.GetData(l, null, data, 0, bytes);
					h = Fnv(h, data);
				}
				Console.WriteLine($"texhash {kind} {asset} {tex.Width}x{tex.Height} {tex.Format} levels={tex.LevelCount} hash={h:x8}");
				if (texPng != null)
				{
					// Raw level-0 bytes as uploaded (B,G,R,A for ColorBgraEXT), for byte-level comparisons.
					Directory.CreateDirectory(texPng);
					var raw = new byte[tex.Width * tex.Height * 4];
					tex.GetData(0, null, raw, 0, raw.Length);
					File.WriteAllBytes(Path.Combine(texPng, asset.Replace('/', '_') + ".raw"), raw);
				}
			}
		}

		// --drawlist FRAME: every flushed sprite/text of that frame's draw, with its public values.
		static void PrintDrawList(IList list)
		{
			if (!drawListFrames.Contains(frame - 1)) return;
			Console.WriteLine($"drawlist frame {frame - 1}: {list.Count} items");
			foreach (object o in list)
			{
				var sb = new StringBuilder("  ").Append(o.GetType().Name);
				for (Type t = o.GetType(); t != null && t != typeof(object); t = t.BaseType)
					foreach (var f in t.GetFields(BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.DeclaredOnly))
					{
						object v = f.GetValue(o);
						if (v is Texture2D tex) v = $"tex:{tex.Name}:{tex.Width}x{tex.Height}:{tex.Format}";
						else if (!(v is ValueType || v is string || v == null)) v = "?" + v.GetType().Name;
						sb.Append(' ').Append(f.Name).Append('=').Append(Convert.ToString(v, CultureInfo.InvariantCulture));
					}
				Console.WriteLine(sb.ToString());
			}
		}
		static StreamWriter dump;
		static string pendingState;

		readonly Game game;
		public RefHarness(Game game) : base(game) { this.game = game; Instance = this; UpdateOrder = int.MaxValue; DrawOrder = int.MaxValue; }

		public static void ParseArgs(string[] a)
		{
			for (int i = 0; i < a.Length; i++)
			{
				switch (a[i])
				{
					case "--game": GameDir = a[++i]; break;
					case "--test": Test = true; break;
					case "--route": routePath = a[++i]; Test = true; break;
					case "--frames": maxFrames = int.Parse(a[++i]); break;
					case "--seed": Seed = int.Parse(a[++i]); break;
					case "--dump": dumpPath = a[++i]; break;
					case "--fields": fieldsPath = a[++i]; break;
					case "--hash-draw": hashDraw = true; break;
					case "--drawlog": drawLog = new StreamWriter(a[++i]) { NewLine = "\n" }; RefDraw.On = true; break;
					case "--save": SaveDir = a[++i]; break;
					case "--name": ProfileName = a[++i]; break;
					case "--avatar":
						AvatarBody = a[++i] == "female" ? Microsoft.Xna.Framework.GamerServices.AvatarBodyType.Female
							: Microsoft.Xna.Framework.GamerServices.AvatarBodyType.Male;
						break;
					case "--widescreen": WideScreen = a[++i] != "0"; break;
					case "--texinfo": texInfo.Add(a[++i]); break;
					case "--drawlist": drawListFrames.Add(int.Parse(a[++i])); break;
					case "--texhash": texHash = true; break;
					case "--texpng": texPng = a[++i]; texHash = true; break;
					case "--shot":
						int f = int.Parse(a[++i]);
						if (!shots.TryGetValue(f, out var l)) shots[f] = l = new List<string>();
						l.Add(a[++i]);
						break;
					default: throw new ArgumentException("unknown argument " + a[i]);
				}
			}
			if (Test && Array.IndexOf(a, "--seed") < 0) Seed = 1;
			if (routePath != null) LoadRoute(routePath);
			if (fieldsPath != null)
				foreach (string raw in File.ReadAllLines(fieldsPath))
				{
					string line = raw.Split('#')[0].Trim();
					if (line.Length > 0) fieldPaths.Add(line);
				}
			if (dumpPath != null) dump = new StreamWriter(dumpPath) { NewLine = "\n" };
		}

		static float F(string s) => float.Parse(s, CultureInfo.InvariantCulture);

		static void LoadRoute(string path)
		{
			foreach (string raw in File.ReadAllLines(path))
			{
				string line = raw.Split('#')[0].Trim();
				if (line.Length == 0) continue;
				string[] w = line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
				if (w[0] == "unplug" || w[0] == "plug") { plugSteps.Add((int.Parse(w[1]), w[0] == "plug")); continue; }
				Buttons held = 0; Vector2 ls = Vector2.Zero, rs = Vector2.Zero; float lt = 0, rt = 0;
				for (int i = 1; i < w.Length; i++)
				{
					string t = w[i];
					if (t == "-") continue;
					int eq = t.IndexOf('=');
					if (eq > 0)
					{
						float v = F(t.Substring(eq + 1));
						switch (t.Substring(0, eq))
						{
							case "LX": ls.X = v; break; case "LY": ls.Y = v; break;
							case "RX": rs.X = v; break; case "RY": rs.Y = v; break;
							case "LT": lt = v; break; case "RT": rt = v; break;
							default: throw new FormatException("route: unknown axis " + t);
						}
						continue;
					}
					held |= t switch
					{
						"A" => Buttons.A, "B" => Buttons.B, "X" => Buttons.X, "Y" => Buttons.Y,
						"Start" => Buttons.Start, "Back" => Buttons.Back,
						"LB" => Buttons.LeftShoulder, "RB" => Buttons.RightShoulder,
						"LS" => Buttons.LeftStick, "RS" => Buttons.RightStick,
						"Up" => Buttons.DPadUp, "Down" => Buttons.DPadDown,
						"Left" => Buttons.DPadLeft, "Right" => Buttons.DPadRight,
						_ => throw new FormatException("route: unknown button " + t),
					};
				}
				padSteps.Add((int.Parse(w[0]), new GamePadState(ls, rs, lt, rt, held)));
			}
			padSteps.Sort((x, y) => x.frame.CompareTo(y.frame));
			plugSteps.Sort((x, y) => x.frame.CompareTo(y.frame));
		}

		// Sets the scripted pad for game update number f (0-based). Components update after
		// Game1.Update (it calls base.Update last), so Update() below sets the next update's input.
		static void SetPadFor(int f)
		{
			GamePadState s = new GamePadState(Vector2.Zero, Vector2.Zero, 0f, 0f, (Buttons)0);
			foreach (var st in padSteps) { if (st.frame <= f) s = st.pad; else break; }
			ScriptedPad = s;
			bool c = true;
			foreach (var st in plugSteps) { if (st.frame <= f) c = st.connected; else break; }
			PadConnected = c;
		}

		public override void Initialize() { SetPadFor(0); Device = GraphicsDevice; base.Initialize(); }

		public override void Update(GameTime gameTime)
		{
			// --texinfo NAME: print a loaded texture's format, size, levels and every texel (debug).
			if (frame == 0 && drawListFrames.Count > 0) DrawListHook = PrintDrawList;
			if (frame == 0 && texHash) PrintTexHashes();
			if (frame == 0)
				foreach (string name in texInfo)
				{
					var tex = game.Content.Load<Texture2D>(name);
					Console.WriteLine($"texinfo {name}: {tex.Format} {tex.Width}x{tex.Height} levels={tex.LevelCount}");
					for (int l = 0; l < tex.LevelCount; l++)
					{
						int w = Math.Max(1, tex.Width >> l), h = Math.Max(1, tex.Height >> l);
						if (tex.Format != SurfaceFormat.Color && tex.Format != SurfaceFormat.ColorBgraEXT) { Console.WriteLine($"  level {l}: {w}x{h} (not dumped)"); continue; }
						var px = new Color[w * h];
						tex.GetData(l, null, px, 0, px.Length);
						var sb = new StringBuilder($"  level {l} {w}x{h}:");
						foreach (var c in px) sb.Append(' ').Append(c.PackedValue.ToString("x8"));
						Console.WriteLine(sb.ToString());
					}
				}
			RefMediaPlayer.Tick();
			pendingState = StateLine();
			frame++;
			SetPadFor(frame);
			if (maxFrames >= 0 && frame >= maxFrames) game.Exit();
		}

		// Called once per drawn frame, after the game's Draw (from RefGame.EndDraw).
		public static void AfterDraw(RenderTarget2D target)
		{
			int f = frame - 1;
			string drawHash = "";
			bool wantShot = shots.TryGetValue(f, out var files);
			if (target != null && (hashDraw || wantShot))
			{
				int w = target.Width, h = target.Height;
				var px = new Color[w * h];
				target.GetData(px);
				if (hashDraw)
				{
					ulong hsh = 14695981039346656037UL;
					foreach (var c in px) { hsh = (hsh ^ c.PackedValue) * 1099511628211UL; }
					drawHash = " draw=" + hsh.ToString("x16");
				}
				if (wantShot)
					foreach (string file in files) using (var fs = File.Create(file)) target.SaveAsPng(fs, w, h);
			}
			if (drawLog != null && pendingState != null)
			{
				drawLog.WriteLine($"F {f}");
				foreach (string line in RefDraw.Frame) drawLog.WriteLine(line);
				drawHash = $" dl={RefDraw.Hash():x16}" + drawHash;
				if (maxFrames >= 0 && frame >= maxFrames) drawLog.Flush();
			}
			RefDraw.Frame.Clear();
			if (dump != null && pendingState != null)
			{
				dump.WriteLine(pendingState + drawHash);
				if (Events.Count > 0) dump.WriteLine($"{f} events: " + string.Join(" | ", Events));
				if (maxFrames >= 0 && frame >= maxFrames) dump.Flush();
			}
			Events.Clear();
			pendingState = null;
		}

		protected override void Dispose(bool disposing) { dump?.Flush(); drawLog?.Flush(); base.Dispose(disposing); }

		// ---- State line --------------------------------------------------------------------------
		// "<frame> screens=[...] music=... <path>=<value> ...". A path starts with a type's full name
		// and a static member, then instance members, with [i] for list/array items, e.g.
		//   BabyMaker.Game1.m_stkScreens[0].m_state
		// Floats print as hex bits; objects without a format print as ?TypeName.
		const BindingFlags Any = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Static | BindingFlags.Instance;

		static readonly Dictionary<string, Type> typeCache = new();
		static Type FindType(string name)
		{
			if (typeCache.TryGetValue(name, out var t)) return t;
			t = typeof(BabyMaker.Game1).Assembly.GetType(name);
			return typeCache[name] = t;
		}

		static object Member(object o, Type type, string name)
		{
			for (Type t = type; t != null; t = t.BaseType)
			{
				var f = t.GetField(name, Any | BindingFlags.DeclaredOnly);
				if (f != null) return f.GetValue(f.IsStatic ? null : o);
				var p = t.GetProperty(name, Any | BindingFlags.DeclaredOnly);
				if (p != null && p.GetIndexParameters().Length == 0) return p.GetValue(p.GetMethod.IsStatic ? null : o);
			}
			throw new MissingMemberException(type.FullName, name);
		}

		static object Resolve(string path)
		{
			// Split "A.B.C.field[2].x" into the longest type prefix and the member chain.
			string[] parts = path.Split('.');
			int k = parts.Length - 1;
			Type type = null;
			for (; k >= 1; k--)
			{
				type = FindType(string.Join(".", parts, 0, k));
				if (type != null) break;
			}
			if (type == null) throw new ArgumentException("fields: no type in " + path);
			object o = null;
			for (int i = k; i < parts.Length; i++)
			{
				string seg = parts[i];
				int idx = -1, br = seg.IndexOf('[');
				if (br >= 0) { idx = int.Parse(seg.Substring(br + 1, seg.Length - br - 2)); seg = seg.Substring(0, br); }
				o = Member(o, o == null ? type : o.GetType(), seg);
				if (idx >= 0) o = o is IList l && idx < l.Count ? l[idx] : null;
				if (o == null) return null;
			}
			return o;
		}

		string StateLine()
		{
			var sb = new StringBuilder();
			sb.Append(frame);
			sb.Append(" screens=");
			Format(sb, Resolve("BabyMaker.Game1.m_stkScreens"));
			sb.Append(" music=").Append(RefMediaPlayer.StateText());
			sb.Append(" rand=").Append(CountingRandom.Calls);
			foreach (string p in fieldPaths)
			{
				sb.Append(' ').Append(p.Substring(p.LastIndexOf('.') + 1)).Append('=');
				object v;
				try { v = Resolve(p); } catch (Exception) { sb.Append("!"); continue; }
				Format(sb, v);
			}
			return sb.ToString();
		}

		static void Format(StringBuilder sb, object v)
		{
			switch (v)
			{
				case null: sb.Append("null"); break;
				case float f: sb.Append(BitConverter.SingleToInt32Bits(f).ToString("x8")); break;
				case double d: sb.Append(BitConverter.DoubleToInt64Bits(d).ToString("x16")); break;
				case bool b: sb.Append(b ? '1' : '0'); break;
				case int i: sb.Append(i); break;
				case string s: sb.Append('"').Append(s).Append('"'); break;
				case Enum e: sb.Append(Convert.ToInt32(e)); break;
				case Vector2 vec: Format(sb, vec.X); sb.Append(','); Format(sb, vec.Y); break;
				case IList list:
					sb.Append('[');
					for (int i = 0; i < list.Count; i++)
					{
						if (i > 0) sb.Append(',');
						object it = list[i];
						if (it != null && !(it is ValueType) && !(it is string)) sb.Append(it.GetType().Name);
						else Format(sb, it);
					}
					sb.Append(']');
					break;
				default: sb.Append('?').Append(v.GetType().Name); break;
			}
		}
	}
}
