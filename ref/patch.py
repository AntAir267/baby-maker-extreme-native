# Turns the ILSpy output of the player's own four assemblies into the FNA reference build's source.
# Usage: python3 -I ref/patch.py DECOMP_DIR OUT_DIR
#
# Only textual edits: the XNA 3.1 / Xbox-only APIs swapped for FNA (XNA 4.0) or ref/shim
# equivalents chosen to draw and behave the same, plus fixes for decompiler artifacts. The game's
# logic is not touched, except one deliberate change: the physics step runs synchronously where the
# game signals its physics thread (DESIGN.md "Physics thread"). No game code lives in this file
# beyond the short fragments being matched.
#
# ILSpy had no XNA assemblies, so XNA enum values appear as numbers (XNA 3.1 numbering). Every
# such number used by the game is mapped here by name; see DESIGN.md "Enum numbering".
import os, re, sys, shutil

src, out = sys.argv[1], sys.argv[2]
ASSEMBLIES = ['BabyMaker', 'RenderLibrary', 'CharImportData', 'FarseerPhysics']
SKIP = {'BabyMaker/BabyMaker/Program.cs'}           # the harness has its own Main

# (assembly, file relative to the assembly folder or None for every file, old, new, expected count)
# expected None = any number (including 0).
SPRITE_BEGIN = ('SpriteSortMode.Deferred, BlendState.NonPremultiplied, SamplerState.LinearClamp, '
                'DepthStencilState.None, RasterizerState.CullCounterClockwise, null, ')
EDITS = [
    # --- Game1 -------------------------------------------------------------------------------
    ('BabyMaker', 'BabyMaker/Game1.cs', 'GraphicsAdapter.DefaultAdapter.IsWideScreen', 'BabyMaker.Ref.RefCore.WideScreen', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs',
     'new VertexDeclaration(((Game)this).GraphicsDevice, VertexPositionColor.VertexElements)', 'VertexPositionColor.VertexDeclaration', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs', 'new BasicEffect(((Game)this).GraphicsDevice, (EffectPool)null)',
     'new BasicEffect(((Game)this).GraphicsDevice)', 1),
    # 3.1's SpriteBatch re-applies Clamp/Linear sampling at End(), so this Wrap never reached a
    # sprite; the 4.0 Begin below passes LinearClamp. (4.0's literal 1 would mean Clamp anyway.)
    ('BabyMaker', 'BabyMaker/Game1.cs', '((Game)this).GraphicsDevice.SamplerStates[0].AddressU = (TextureAddressMode)1;',
     '((Game)this).GraphicsDevice.SamplerStates[0] = SamplerState.LinearWrap;', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs', '((Game)this).GraphicsDevice.SamplerStates[0].AddressV = (TextureAddressMode)1;', '', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs', 'spriteBatch.Begin((SpriteBlendMode)1, (SpriteSortMode)0, (SaveStateMode)0, ',
     'spriteBatch.Begin(' + SPRITE_BEGIN, 3),
    # ILSpy writes base.X() calls as ((Game)this).X() when the XNA assemblies aren't at hand.
    ('BabyMaker', 'BabyMaker/Game1.cs', '((Game)this).Initialize();', 'base.Initialize();', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs', '((Game)this).OnExiting(sender, args);', 'base.OnExiting(sender, args);', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs', '((Game)this).Update(gameTime);', 'base.Update(gameTime);', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs', '((Game)this).Draw(gameTime);', 'base.Draw(gameTime);', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs', 'using Microsoft.Xna.Framework.Storage;', 'using BabyMaker.Ref.Storage;', 1),
    ('BabyMaker', 'BabyMaker/Game1.cs', 'using Microsoft.Xna.Framework.Media;',
     'using Microsoft.Xna.Framework.Media;\nusing MediaPlayer = BabyMaker.Ref.RefMediaPlayer;', 1),
    ('BabyMaker', 'MusicPlayer/Mp3MusicPlayer.cs', 'using Microsoft.Xna.Framework.Media;',
     'using Microsoft.Xna.Framework.Media;\nusing MediaPlayer = BabyMaker.Ref.RefMediaPlayer;', 1),
    ('BabyMaker', 'Screens/TransitionHelper.cs', 'using Microsoft.Xna.Framework.Graphics;',
     'using Microsoft.Xna.Framework;\nusing Microsoft.Xna.Framework.Graphics;', 1),
    # --- Physics thread -> synchronous step (see DESIGN.md) ------------------------------------
    ('BabyMaker', 'Screens/GameScreen.cs', 'AutoResetEvent', 'BabyMaker.Ref.RefSyncEvent', 4),
    ('BabyMaker', 'Screens/GameScreen.cs', 'physicsThread.SetProcessorAffinity(new int[1] { 3 });', '', 1),
    ('BabyMaker', 'Screens/GameScreen.cs', 'physicsThread = new Thread(PhysicsThreadProc);', '', 1),
    ('BabyMaker', 'Screens/GameScreen.cs', 'physicsThread.Start();', 'myLock1.OnSet = PhysicsThreadProc;', 1),
    ('BabyMaker', 'Screens/GameScreen.cs', 'while (!m_bExit)', 'if (!m_bExit)', 1),
    # --- RenderLibrary ---------------------------------------------------------------------------
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'sm_rand = new Random();', 'sm_rand = new BabyMaker.Ref.CountingRandom(BabyMaker.Ref.RefCore.Seed);', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'new VertexDeclaration(device, VertexPositionColorTexture.VertexElements)',
     'VertexPositionColorTexture.VertexDeclaration', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'new VertexDeclaration(device, VertexPositionColor.VertexElements)',
     'VertexPositionColor.VertexDeclaration', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'device.RenderState.PointSize = 10f;', '', 3),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', '((Effect)sm_defaultEffect).CommitChanges();',
     'sm_defaultEffect.CurrentTechnique.Passes[0].Apply();', 2),
    # XNA 3.1 PrimitiveType: PointList=1 LineList=2 LineStrip=3 TriangleList=4 (4.0/FNA: 4 = PointListEXT).
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', '(PrimitiveType)3', 'PrimitiveType.LineStrip', 2),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', '(PrimitiveType)4', 'PrimitiveType.TriangleList', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'device.DrawUserPrimitives<VertexPositionColor>((PrimitiveType)1, array2, 0, 1);',
     'device.DrawUserPrimitives<VertexPositionColor>(PrimitiveType.PointListEXT, array2, 0, 1);', 1),
    # 3.1's Deferred SpriteBatch applies its own blend state inside End(), so these render-state
    # writes never reached a sprite: "additive" sprites drew alpha-blended on the Xbox. Kept as no-ops.
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'device.RenderState.AlphaBlendEnable = true;', '', 2),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'device.RenderState.SourceBlend = (Blend)5;', '', 2),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'device.RenderState.DestinationBlend = (Blend)2;', '', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'device.RenderState.DestinationBlend = (Blend)6;', '', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'batch.Begin((SpriteBlendMode)1, (SpriteSortMode)0, (SaveStateMode)0, ',
     'batch.Begin(' + SPRITE_BEGIN, 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', '(Nullable)', '(Rectangle?)', 2),
    # 3.1's Color(Color rgb, float alpha) only sets alpha; 4.0's Color * alpha would premultiply.
    ('RenderLibrary', 'Renderer/AnimateParticle.cs',
     'm_spr.Color = new Color(new Color((1f - num) * m_cStartColor.ToVector3() + num * m_cFadeColor.ToVector3()), m_spr.Alpha);',
     'm_spr.Color = BabyMaker.Ref.RefCore.WithAlpha(new Color((1f - num) * m_cStartColor.ToVector3() + num * m_cFadeColor.ToVector3()), m_spr.Alpha);', 1),
    ('RenderLibrary', 'Renderer/SpriteManager.cs', 'sm_drawList.Sort(spriteComparer);',
     'BabyMaker.Ref.LegacySort.Sort(sm_drawList, spriteComparer);', 1),
    # Debug hook: lets the harness print a flushed draw list (--drawlist FRAME); no effect otherwise.
    ('RenderLibrary', 'Renderer/SpriteManager.cs', '\t\tsm_drawList.Clear();\n\t\tsm_iTextIndex = 0;',
     '\t\tBabyMaker.Ref.RefCore.DrawListHook?.Invoke(sm_drawList);\n\t\tsm_drawList.Clear();\n\t\tsm_iTextIndex = 0;', 1),
    ('RenderLibrary', 'Skeleton/AnimBone.cs', 'm_lJointStates.Sort(new TimedJointStateComparer());',
     'BabyMaker.Ref.LegacySort.Sort(m_lJointStates, new TimedJointStateComparer());', 1),
    ('RenderLibrary', 'SoundManager.cs', 'content.Load<SoundEffect>(filename)', 'BabyMaker.Ref.RefAudio.Load(content, filename)', 1),
    ('RenderLibrary', 'AttackSound.cs', 'm_effect.Play(', 'BabyMaker.Ref.RefAudio.Play(m_effect, ', 1),
    ('RenderLibrary', 'ControlManager.cs', 'GamePad.GetState(', 'BabyMaker.Ref.RefInput.GetState(', 3),
    ('RenderLibrary', 'ControlManager.cs', 'GamePad.GetCapabilities(', 'BabyMaker.Ref.RefInput.GetCapabilities(', 2),
    ('RenderLibrary', 'ControlManager.cs', 'GamePad.SetVibration(', 'BabyMaker.Ref.RefInput.SetVibration(', 1),
    ('RenderLibrary', 'ControlManager.cs', 'Keyboard.GetState()', 'BabyMaker.Ref.RefInput.GetKeyboard()', 3),
    ('RenderLibrary', 'ControlManager.cs', 'Mouse.GetState()', 'BabyMaker.Ref.RefInput.GetMouse()', 3),
    # --- Draw log (ref/shim/DrawLog.cs): every SpriteBatch/device draw call, logged then made -----
    # (after the Begin edits above, which these match in their 4.0 form)
    ('BabyMaker', 'BabyMaker/Game1.cs', 'spriteBatch.Begin(SpriteSortMode', 'BabyMaker.Ref.RefDraw.Begin(spriteBatch, SpriteSortMode', 3),
    ('BabyMaker', 'BabyMaker/Game1.cs', 'spriteBatch.End();', 'BabyMaker.Ref.RefDraw.End(spriteBatch);', 3),
    ('BabyMaker', 'BabyMaker/Game1.cs', '((Game)this).GraphicsDevice.Clear(', 'BabyMaker.Ref.RefDraw.Clear(((Game)this).GraphicsDevice, ', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'batch.Begin(SpriteSortMode', 'BabyMaker.Ref.RefDraw.Begin(batch, SpriteSortMode', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'batch.End();', 'BabyMaker.Ref.RefDraw.End(batch);', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'batch.Draw(', 'BabyMaker.Ref.RefDraw.Draw(batch, ', 2),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'batch.DrawString(', 'BabyMaker.Ref.RefDraw.DrawString(batch, ', 2),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'batch.GraphicsDevice.Clear(', 'BabyMaker.Ref.RefDraw.Clear(batch.GraphicsDevice, ', 1),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'device.DrawUserPrimitives<VertexPositionColor>(',
     'BabyMaker.Ref.RefDraw.Prim<VertexPositionColor>(device, ', 3),
    ('RenderLibrary', 'Renderer/SceneRenderer.cs', 'device.DrawUserPrimitives<VertexPositionColorTexture>(',
     'BabyMaker.Ref.RefDraw.Prim<VertexPositionColorTexture>(device, ', 1),
    # --- Farseer -------------------------------------------------------------------------------
    # Sorting as the old runtime did it (ref/shim/LegacySort.cs; DESIGN.md "Sorting").
    ('FarseerPhysics', 'FarseerGames.FarseerPhysics.Collisions/SelectiveSweepCollider.cs', '_xStubs.Sort(_comparer);',
     'BabyMaker.Ref.LegacySort.Sort(_xStubs, _comparer);', 1),
    ('FarseerPhysics', 'FarseerGames.FarseerPhysics.Collisions/SelectiveSweepCollider.cs', '_yStubs.Sort(_comparer);',
     'BabyMaker.Ref.LegacySort.Sort(_yStubs, _comparer);', 1),
    ('FarseerPhysics', 'FarseerGames.FarseerPhysics.Collisions/Vertices.cs', 'list.Sort();', 'BabyMaker.Ref.LegacySort.Sort(list);', 1),
    ('FarseerPhysics', 'FarseerGames.FarseerPhysics.Collisions/Vertices.cs', 'Nullable ', 'Vector2? ', None),
    ('FarseerPhysics', 'FarseerGames.FarseerPhysics.Collisions/Vertices.cs', 'out Nullable entrance', 'out Vector2? entrance', None),
]

# Regex edits applied to every file: (pattern, replacement, assemblies or None)
REGEX = [
    # Every read of the frame time goes through the harness clock (fixed 16.667 ms in --test runs).
    (re.compile(r'\b((?:\w+\.)*\w+)\.ElapsedGameTime\b'), r'BabyMaker.Ref.RefCore.Elapsed(\1)', None),
]

# XNA math "ref overloads" write their result through a final out parameter; ILSpy without the XNA
# assemblies printed it as ref. Every XNA math static call whose last argument is `ref x` is such an
# overload (XNA has no math method whose last parameter is a plain ref), so that ref becomes out.
MATH_CALL = re.compile(r'\b(Vector2|Vector3|Vector4|Matrix|Quaternion)\.(\w+)\(')

def split_args(s):
    parts, depth, cur = [], 0, ''
    for ch in s:
        if ch in '([{': depth += 1
        elif ch in ')]}': depth -= 1
        if ch == ',' and depth == 0:
            parts.append(cur); cur = ''
        else:
            cur += ch
    parts.append(cur)
    return parts

def fix_math_out(text):
    n, pos, outp = 0, 0, []
    while True:
        m = MATH_CALL.search(text, pos)
        if not m:
            outp.append(text[pos:]); break
        i, depth = m.end(), 1
        while depth and i < len(text):
            if text[i] == '(': depth += 1
            elif text[i] == ')': depth -= 1
            i += 1
        args = text[m.end():i - 1]
        parts = split_args(args)
        last = parts[-1]
        if len(parts) >= 2 and last.lstrip().startswith('ref '):
            k = last.index('ref ')
            parts[-1] = last[:k] + 'out ' + last[k + 4:]
            n += 1
            outp.append(text[pos:m.end()] + ','.join(parts) + ')')
        else:
            # Leave the call as is, but keep scanning inside it for nested calls.
            outp.append(text[pos:m.end()])
            i = m.end()
        pos = i
    return ''.join(outp), n

if os.path.isdir(out):
    shutil.rmtree(out)
counts = {i: 0 for i in range(len(EDITS))}
math_fixes = 0
for asm in ASSEMBLIES:
    base = os.path.join(src, asm)
    for root, dirs, files in os.walk(base):
        for name in sorted(files):
            if not name.endswith('.cs'):
                continue
            path = os.path.join(root, name)
            rel = os.path.relpath(path, base)
            if f'{asm}/{rel}' in SKIP or rel.startswith('Properties' + os.sep):
                continue
            text = open(path, encoding='utf-8').read()
            for i, (a, f, old, new, _) in enumerate(EDITS):
                if a == asm and (f is None or f == rel):
                    counts[i] += text.count(old)
                    text = text.replace(old, new)
            for pat, rep, asms in REGEX:
                if asms is None or asm in asms:
                    text = pat.sub(rep, text)
            text, k = fix_math_out(text)
            math_fixes += k
            dst = os.path.join(out, asm, rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            open(dst, 'w', encoding='utf-8').write(text)

bad = []
for i, (a, f, old, new, want) in enumerate(EDITS):
    print(f'{counts[i]:4d}  {a}/{f}: {old[:70]}')
    if want is not None and counts[i] != want:
        bad.append(f'{a}/{f}: {old[:70]} (found {counts[i]}, expected {want})')
print(f'{math_fixes:4d}  XNA math ref->out fixes')
if bad:
    sys.exit('unexpected source, edit counts differ:\n  ' + '\n  '.join(bad))
