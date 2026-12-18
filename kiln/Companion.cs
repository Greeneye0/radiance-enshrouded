using System;
using System.Collections.Generic;
using System.IO.MemoryMappedFiles;
using Kiln;

namespace RadianceControls;
#pragma warning disable KILNX033
public enum LightColor {
    [Swatch("#FF8958")] Torch,
    [Swatch("#FFAA5A")] Candle,
    [Swatch("#FFD6AA")] WarmWhite,
    [Swatch("#FFFFFF")] White,
    [Swatch("#96BEFF")] Moonlight,
    [Swatch("#78DCFF")] IceBlue,
    [Swatch("#50FF8C")] Emerald,
    [Swatch("#B46EFF")] Violet,
    [Swatch("#FF3C32")] Crimson,
    [Swatch("#777777")] Custom
}

public sealed class CustomColorOptions
{
    [Comment("Adjusting this channel selects Custom. Your custom mix is kept when you pick another swatch.")]
    [Range(0, 255, 1)] public int Red { get; set; } = 255;
    [Comment("Adjusting this channel selects Custom. Your custom mix is kept when you pick another swatch.")]
    [Range(0, 255, 1)] public int Green { get; set; } = 137;
    [Comment("Adjusting this channel selects Custom. Your custom mix is kept when you pick another swatch.")]
    [Range(0, 255, 1)] public int Blue { get; set; } = 88;
}

public sealed class LightOptions
{
    [Comment("100% matches a Wax Torch. Higher values make the light brighter.")]
    [Range(10, 300, 10, Unit = "%", SoftMin = true, SoftMax = true)] public double Brightness { get; set; } = 100;
    [Comment("How far the light reaches.")]
    [Range(2, 300, 1, Unit = "m", SoftMin = true)] public double Radius { get; set; } = 45;
    [Comment("Height above your feet. Negative values place the light below them.")]
    [Range(-5, 10, 0.1, Unit = "m")] public double Height { get; set; } = 1.3;
}

public sealed class AreaLightOptions
{
    [Comment("Also light the ground around your character.")]
    [PreviewImage("previews/area-light.png")]
    public bool Enabled { get; set; } = true;
    [Comment("Keep the area light on while gliding or flying. When off, it rests in the air and comes back on landing.")]
    public bool InFlight { get; set; } = false;
}

public sealed class EffectsOptions
{
    [Comment("Let the light cast shadows. This can reduce frame rate.")]
    public bool Shadows { get; set; } = false;
    [Comment("Zero gives a steady light. One matches the original torch effect.")]
    [Range(0, 20, 0.1)] public double Flicker { get; set; } = 1;
}

public sealed class MultiplayerOptions
{
    [Comment("Tell other Radiance players about your light.")]
    public bool ShareMyLight { get; set; } = true;
    [Comment("Show lights shared by other Radiance players.")]
    public bool ShowOtherLights { get; set; } = true;
}

public sealed class Preferences
{
[Comment("Switch your light on or off. Dusk to dawn can change it again at the next transition. Disable both launcher entries to skip loading next time.")]
    [PreviewImage("previews/light.png")]
    public bool Enabled { get; set; } = true;
    [Comment("Pick a light color or select Custom to recall your own mix.")]
    [PreviewImage("previews/colors.png")]
    public LightColor Color { get; set; } = LightColor.Torch;
    [Comment("Switch on at dusk and off after dawn. Manual changes last until the next transition.")]
    public bool DuskToDawn { get; set; } = false;
    public CustomColorOptions CustomColor { get; set; } = new();
    public LightOptions Light { get; set; } = new();
    public AreaLightOptions AreaLight { get; set; } = new();
    public EffectsOptions Effects { get; set; } = new();
    public MultiplayerOptions Multiplayer { get; set; } = new();
}

#pragma warning restore KILNX033
public sealed class Companion : Mod
{
    // Colors are one logical edit. Keep the saved custom mix independent of
    // the selected preset, and wait for all three native acknowledgements.
    internal static readonly int[] Palette={ 0xFF8958, 0xFFAA5A, 0xFFD6AA, 0xFFFFFF, 0x96BEFF, 0x78DCFF, 0x50FF8C, 0xB46EFF, 0xFF3C32 };
    LightColor previous;
    int previousCustom, applied=-1;

    static int Mix(Preferences p) =>
        p.CustomColor.Red<<16 | p.CustomColor.Green<<8 | p.CustomColor.Blue;

    internal void SnapshotColor(Preferences p)
    {
        previous=p.Color;
        previousCustom=Mix(p);
        applied=-1;
    }

    internal bool SyncColor(MemoryMappedViewAccessor view,Preferences p)
    {
        int custom=Mix(p);
        bool dirty=false;
        if(custom!=previousCustom && p.Color==previous && p.Color!=LightColor.Custom){
            p.Color=LightColor.Custom;
            dirty=true;
        }
        if(p.Color!=previous || custom!=previousCustom){
            int rgb=p.Color==LightColor.Custom?custom:Palette[(int)p.Color];
            for(int i=0;i<3;i++) view.Write(156+i*4,1+((rgb>>(16-8*i))&255));
            previous=p.Color;
            previousCustom=custom;
            applied=rgb;
            return dirty;
        }
        int color=0;
        for(int i=0;i<3;i++){
            if(view.ReadInt32(156+i*4)!=0)return false;
            int channel=view.ReadInt32(28+i*4);
            if(channel<0||channel>255)return false;
            color=(color<<8)|channel;
        }
        if(applied==color)return false;
        applied=color;
        int index=Array.IndexOf(Palette,color);
        var choice=index<0?LightColor.Custom:(LightColor)index;
        if(p.Color==LightColor.Custom && color==custom)return false;
        dirty=p.Color!=choice;
        p.Color=previous=choice;
        if(index<0 && color!=custom){
            p.CustomColor.Red=color>>16;
            p.CustomColor.Green=(color>>8)&255;
            p.CustomColor.Blue=color&255;
            previousCustom=color;
            dirty=true;
        }
        return dirty;
    }

    static readonly string Id = "radiance", Title = "Radiance - Player Light Source";
    internal record Field(Func<Preferences,int> Read, Action<Preferences,int> Write, int Min, int Max);
    internal static readonly Field[] Fields = {
new(s=>s.Enabled?1:0,(s,v)=>s.Enabled=v!=0,0,1),
        new(s=>s.Effects.Shadows?1:0,(s,v)=>s.Effects.Shadows=v!=0,0,1),
        new(s=>s.DuskToDawn?1:0,(s,v)=>s.DuskToDawn=v!=0,0,1),
        new(s=>s.AreaLight.Enabled?1:0,(s,v)=>s.AreaLight.Enabled=v!=0,0,1),
        new(s=>s.Multiplayer.ShareMyLight?1:0,(s,v)=>s.Multiplayer.ShareMyLight=v!=0,0,1),
        new(s=>s.Multiplayer.ShowOtherLights?1:0,(s,v)=>s.Multiplayer.ShowOtherLights=v!=0,0,1),
        new(s=>s.CustomColor.Red,(s,v)=>s.CustomColor.Red=v,0,255),
        new(s=>s.CustomColor.Green,(s,v)=>s.CustomColor.Green=v,0,255),
        new(s=>s.CustomColor.Blue,(s,v)=>s.CustomColor.Blue=v,0,255),
        new(s=>(int)Math.Round(s.Light.Brightness*0.1),(s,v)=>s.Light.Brightness=v/0.1,0,20000),
        new(s=>(int)Math.Round(s.Light.Radius*10),(s,v)=>s.Light.Radius=v/10.0,5,3000),
        new(s=>(int)Math.Round(s.Light.Height*10),(s,v)=>s.Light.Height=v/10.0,-50,100),
        new(s=>(int)Math.Round(s.Effects.Flicker*10),(s,v)=>s.Effects.Flicker=v/10.0,0,200),
        new(s=>s.AreaLight.InFlight?1:0,(s,v)=>s.AreaLight.InFlight=v!=0,0,1)
    };
    internal static readonly (string id,string label)[] Actions = {
("Toggle","Toggle light"),
        ("Menu","Open light settings")
    };
    readonly List<KeyBinding> keys = new();
    readonly List<int> defaults = new();
    readonly int[] last = new int[Fields.Length];
    MemoryMappedFile? file;
    MemoryMappedViewAccessor view = null!;
    ModConfig<Preferences> config = null!;
    MenuEntry? button;
    bool? displayed;
    int requested;
    long next;
    bool initial = true;

    public override void OnLoad()
    {
        config=Config.Register<Preferences>(ConfigKind.Client);
        for(int i=0;i<Fields.Length;i++) last[i]=Fields[i].Read(config.Value);
        SnapshotColor(config.Value);
        file=MemoryMappedFile.CreateOrOpen(@"Local\Greeneye."+Id+".Controls.1."+Environment.ProcessId,1536);
        view=file.CreateViewAccessor(0,1536);
        // A fault-disabled instance can leave its mapping alive until GC.
        // Discard pending requests and key overrides before the new handshake.
        view.WriteArray(0,new byte[1536],0,1536);
        if(last[0]==0) view.Write(132,1);
        Context.Tick.Pre+=Tick;
    }

    void ShowSwitch(bool enabled)
    {
        if(displayed==enabled)return;
        string text=(enabled?"Disable ":"Enable ")+"Radiance";
        Action click=()=>System.Threading.Interlocked.Exchange(ref requested,enabled?1:2);
        if(button==null)button=Ui.Menus.Add(MenuLocation.PauseMenu,text,click);
        else {button.Text=text;button.OnClick=click;}
        displayed=enabled;
    }

    internal static string DefaultKey(int k)
    {
        // Kiln reserves primary mouse clicks for its UI. An empty Kiln
        // binding inherits the native gesture until a replacement is chosen.
        if (k == 0 || (k & 255) is 1 or 2) return "None";
        uint vk = (uint)(k & 255);
        int mods = k >> 8;
        if (vk == 0) {
            int bit = mods & -mods;
            vk = bit == 1 ? 17u : bit == 2 ? 16u : 18u;
            mods &= ~bit;
        }
        string text=new KeyChord(vk,(KeyMods)mods).ToString();
        try { KeyChord.Parse(text); return text; }
        catch(FormatException){ return "None"; }
    }

    internal static int Keyboard(KeyChord c)
    {
        if (c.VirtualKey > 255) return 0; // wheel events belong to map zoom
        int mod = c.VirtualKey switch { 16 => 2, 17 => 1, 18 => 4, _ => 0 };
        return 1 + ((mod == 0 ? (int)c.VirtualKey : 0) | (((int)c.Mods | mod) << 8));
    }

    internal static int Pad(KeyChord c)
    {
        if (!c.IsPad) return 0;
        int bits = 1 << ((int)c.VirtualKey-0x200);
        if ((c.Mods & KeyMods.PadLB)!=0) bits |= 0x100;
        if ((c.Mods & KeyMods.PadRB)!=0) bits |= 0x200;
        if ((c.Mods & KeyMods.PadLT)!=0) bits |= 0x10000;
        if ((c.Mods & KeyMods.PadRT)!=0) bits |= 0x20000;
        return bits;
    }

    internal static bool Sync(MemoryMappedViewAccessor view, Preferences prefs, int[] last, bool initial, bool separateColor=false)
    {
        bool dirty=false;
        for(int i=0;i<Fields.Length;i++){
            if(separateColor && i>=6 && i<=8)continue;
            var f=Fields[i];
            int want=f.Read(prefs), offset=4*(i+1);
            if(want!=last[i] || (initial && i==0 && want==0) ||
               (initial && Id=="continue" && i==1 && want==1)){ // a hidden address stays hidden
                view.Write(128+offset,Math.Clamp(want,f.Min,f.Max)-f.Min+1);
                last[i]=want;
            } else if(view.ReadInt32(128+offset)==0){
                int got=view.ReadInt32(offset);
                if(got==want || got<f.Min || got>f.Max)continue;
                f.Write(prefs,got);
                last[i]=got;
                dirty=true;
            }
        }
        return dirty;
    }

    void Tick(in TickInfo tick)
    {
        long now=Environment.TickCount64;
        if(now<next)return;
        next=now+150;
        if(view.ReadInt32(0)!=1)return;
        int change=System.Threading.Interlocked.Exchange(ref requested,0);
        if(change!=0) Fields[0].Write(config.Value,change-1);
        bool dirty=Sync(view,config.Value,last,initial,Id=="radiance");
        dirty |= SyncColor(view,config.Value);
        initial=false;
        if(view.ReadInt32(132)==0)ShowSwitch(view.ReadInt32(4)!=0);
        if(dirty || change!=0)config.Save();
        while(keys.Count<Actions.Length){
            int i=keys.Count;
            var a=Actions[i];
            int code=view.ReadInt32(256+i*4);
            var bytes=new byte[128];
            view.ReadArray(1024+i*128,bytes,0,128);
            string extra=System.Text.Encoding.UTF8.GetString(bytes).TrimEnd('\0');
            string primary=DefaultKey(code);
            extra=extra.Replace("Pad:","").Replace("NoPad","").TrimEnd(',', ' ');
            if(primary=="None" && code!=0){
                string native=(code==513?"Shift+Mouse1":"native key");
                extra=native+(extra.Length>0?", "+extra:"");
            }
            string label=a.label+(extra.Length>0?" ("+extra+")":"");
            var key=KeyBindings.Register(Id+"."+a.id,primary,null,label,Title);
            if(Id=="find")key.Consume=false;
            keys.Add(key);
            defaults.Add(primary=="None"?0:code);
        }
        for(int i=0;i<keys.Count;i++){
            var key=keys[i];
            int k=Keyboard(key.KeyboardKey);
            view.Write(512+i*4,k==defaults[i]+1?0:k);
            view.Write(768+i*4,Pad(key.PadKey));
        }
    }

    public override void OnUnload()
    {
        Context.Tick.Pre-=Tick;
        button?.Dispose();
        foreach(var key in keys)key.Dispose();
        keys.Clear();
        defaults.Clear();
        view?.Dispose();
        file?.Dispose();
        button=null;
        displayed=null;
        requested=0;
        initial=true;
    }
}


