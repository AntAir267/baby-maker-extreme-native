// XNA 3.1 GamerServices stand-ins for the FNA reference build (FNA has no GamerServices).
// One profile is always signed in on every pad, not to Live, trial mode is off, the Guide is never
// visible. Avatars: a description with the body type chosen by --avatar (no Xbox avatar assets
// exist off the console), and a renderer that draws nothing but logs that it was asked to draw.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Threading;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;

namespace Microsoft.Xna.Framework.GamerServices
{
	public enum GamerPrivilegeSetting { Blocked, Everyone, FriendsOnly }
	public enum AvatarBodyType { Female, Male }

	public class GamerPrivileges
	{
		public bool AllowPurchaseContent => false;
		public GamerPrivilegeSetting AllowCommunication => GamerPrivilegeSetting.Blocked;
	}

	public class GamerProfile
	{
		static Texture2D picture;
		// A plain 64x64 gamer picture (the Xbox one is 64x64 [guess: XNA docs]).
		public Texture2D GamerPicture
		{
			get
			{
				if (picture == null)
				{
					var gd = BabyMaker.Ref.RefCore.Device;
					picture = new Texture2D(gd, 64, 64);
					var px = new Color[64 * 64];
					Array.Fill(px, new Color(128, 128, 128, 255));
					picture.SetData(px);
				}
				return picture;
			}
		}
	}

	public class Gamer
	{
		public string Gamertag { get; internal set; }
		public static GamerCollection<SignedInGamer> SignedInGamers { get; } = SignedInGamer.MakeAll();
		public GamerProfile GetProfile() => new GamerProfile();
	}

	public class SignedInGamer : Gamer
	{
		public PlayerIndex PlayerIndex { get; internal set; }
		public bool IsSignedInToLive => false;
		public GamerPrivileges Privileges { get; } = new GamerPrivileges();
		public AvatarDescription Avatar { get; } = new AvatarDescription();

		internal static GamerCollection<SignedInGamer> MakeAll()
		{
			var list = new List<SignedInGamer>();
			for (int i = 0; i < 4; i++)
				list.Add(new SignedInGamer { Gamertag = BabyMaker.Ref.RefCore.ProfileName, PlayerIndex = (PlayerIndex)i });
			return new GamerCollection<SignedInGamer>(list);
		}
	}

	public class GamerCollection<T> : IEnumerable<T> where T : Gamer
	{
		readonly List<T> items;
		internal GamerCollection(List<T> items) { this.items = items; }
		public int Count => items.Count;
		public GamerCollectionEnumerator<T> GetEnumerator() => new GamerCollectionEnumerator<T>(items);
		IEnumerator<T> IEnumerable<T>.GetEnumerator() => items.GetEnumerator();
		IEnumerator IEnumerable.GetEnumerator() => items.GetEnumerator();
	}

	public struct GamerCollectionEnumerator<T> : IEnumerator<T> where T : Gamer
	{
		readonly List<T> items;
		int index;
		internal GamerCollectionEnumerator(List<T> items) { this.items = items; index = -1; }
		public T Current => items[index];
		object IEnumerator.Current => Current;
		public bool MoveNext() => ++index < items.Count;
		public void Reset() { index = -1; }
		public void Dispose() { }
	}

	public class GamerServicesComponent : GameComponent
	{
		public GamerServicesComponent(Game game) : base(game) { }
	}

	public class AvatarDescription
	{
		public AvatarBodyType BodyType { get; } = BabyMaker.Ref.RefCore.AvatarBody;
		public float Height => 1.7f;   // metres [guess: a typical XNA avatar height; only scales the drawing]
		public static AvatarDescription CreateRandom() => new AvatarDescription();
	}

	public struct AvatarExpression { }

	public class AvatarRenderer
	{
		public AvatarRenderer(AvatarDescription description) { }
		public Matrix World { get; set; }
		public Matrix View { get; set; }
		public Matrix Projection { get; set; }
		public void Draw(IList<Matrix> bones, AvatarExpression expression) { BabyMaker.Ref.RefCore.Event("avatar-draw"); BabyMaker.Ref.RefDraw.Avatar(World, View, Projection, bones); }
	}

	sealed class DoneResult : IAsyncResult
	{
		public object Value;
		public object AsyncState => null;
		public WaitHandle AsyncWaitHandle => null;
		public bool CompletedSynchronously => true;
		public bool IsCompleted => true;
	}

	public static class Guide
	{
		public static bool IsVisible => false;
		public static bool IsTrialMode => false;

		public static void ShowMarketplace(PlayerIndex player) { BabyMaker.Ref.RefCore.Event("marketplace"); }

		public static void ShowComposeMessage(PlayerIndex player, string text, IEnumerable<Gamer> recipients)
		{
			BabyMaker.Ref.RefCore.Event("compose \"" + text + "\"");
		}

		public static IAsyncResult BeginShowStorageDeviceSelector(PlayerIndex player, AsyncCallback callback, object state)
		{
			var r = new DoneResult { Value = new BabyMaker.Ref.Storage.StorageDevice() };
			callback?.Invoke(r);
			return r;
		}

		public static IAsyncResult BeginShowStorageDeviceSelector(AsyncCallback callback, object state)
			=> BeginShowStorageDeviceSelector(PlayerIndex.One, callback, state);

		public static BabyMaker.Ref.Storage.StorageDevice EndShowStorageDeviceSelector(IAsyncResult result)
			=> (BabyMaker.Ref.Storage.StorageDevice)((DoneResult)result).Value;
	}
}

namespace BabyMaker.Ref.Storage
{
	// XNA 3.1's synchronous storage API, backed by a folder (RefCore.SaveDir).
	public class StorageDevice
	{
		public bool IsConnected => true;
		public StorageContainer OpenContainer(string titleName)
		{
			string path = System.IO.Path.Combine(BabyMaker.Ref.RefCore.SaveDir, titleName);
			System.IO.Directory.CreateDirectory(path);
			return new StorageContainer { Path = path };
		}
	}

	public class StorageContainer : IDisposable
	{
		public string Path { get; internal set; }
		public void Dispose() { }
	}
}
