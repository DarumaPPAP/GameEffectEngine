struct Screen
{
    float4 Position : SV_Position;
};

Screen ScreenVS(uint Id : SV_VertexID)
{
    Screen V;
    V.Position = float4((Id & 1) * 2.0 - 1.0, 1.0 - (Id >> 1) * 2.0, 0.5, 1);
    return V;
}

Texture2D<float4> Image;
float4 ScreenPS(Screen V) : SV_Target
{
    return Image.Load(int3(int2(V.Position.xy), 0));
}

struct Plane
{
    float4 Position : SV_Position;
    float2 Local : TEXCOORD0;
    nointerpolation float4 Shape : TEXCOORD1;
    nointerpolation float4 Color : TEXCOORD2;
    float Fade : TEXCOORD3;
    nointerpolation float4 Motion : TEXCOORD4;
    nointerpolation float4 Cell : TEXCOORD5;
    nointerpolation float4 Border : TEXCOORD6;
    nointerpolation float4 Dissolve : TEXCOORD7;
};

Plane PlaneVS(uint Id : SV_VertexID, float4 CenterX : ATTRIB0, float4 YDepth : ATTRIB1,
              float4 Shape : ATTRIB2, float4 Color : ATTRIB3, float4 Ribbon : ATTRIB4,
              float4 Motion : ATTRIB5, float4 Cell : ATTRIB6, float4 Border : ATTRIB7, float4 Dissolve : ATTRIB8)
{
    Plane V;
    V.Local = float2(Id & 1, Id >> 1) * 2.0 - 1.0;
    float W = 1 + dot(V.Local, YDepth.zw);
    V.Position = float4(CenterX.xy + CenterX.zw * V.Local.x + YDepth.xy * V.Local.y, 0.5 * W, W);
    V.Shape = Shape;
    V.Color = Color;
    V.Motion = Motion;
    V.Cell = Cell;
    V.Border = Border;
    V.Dissolve = Dissolve;
    V.Fade = 1;
    if (Shape.x == -2)
    {
        // 隣接区間が共有する断面から左右の頂点を作る。
        bool End = (Id & 1) != 0;
        float4 Section = End ? YDepth : CenterX;
        W = End ? Shape.w : Shape.z;
        V.Position = float4(Section.xy + Section.zw * V.Local.y, 0.5 * W, W);
        V.Local = float2(End ? Ribbon.y : Ribbon.x, 0.5 - V.Local.y * 0.5 + Shape.y);
        V.Fade = End ? Ribbon.w : Ribbon.z;
    }
    return V;
}

Plane MeshVS(float4 X : ATTRIB0, float4 Y : ATTRIB1, float4 W : ATTRIB2, float4 Color : ATTRIB3,
             float4 Ribbon : ATTRIB4, float4 Motion : ATTRIB5, float4 Cell : ATTRIB6,
             float4 Border : ATTRIB7, float4 Dissolve : ATTRIB8, float3 Position : ATTRIB9, float2 UV : ATTRIB10)
{
    Plane V;
    float4 P = float4(Position, 1);
    float Depth = dot(P, W);
    V.Position = float4(dot(P, X), dot(P, Y), 0.5 * Depth, Depth);
    V.Local = UV;
    V.Shape = float4(-3, 0, 0, 0);
    V.Color = Color;
    V.Fade = 1;
    V.Motion = Motion;
    V.Cell = Cell;
    V.Border = Border;
    V.Dissolve = Dissolve;
    return V;
}

Texture2D<float4> Mask;
Texture2D<float4> Noise;

float3 LinearRGB(float3 Value)
{
    return lerp(Value / 12.92, pow((Value + 0.055) / 1.055, 2.4), step(0.04045, Value));
}

float4 PlanePS(Plane V) : SV_Target
{
    float2 UV = V.Shape.x <= -2 ? V.Local : 0.5 + 0.5 * float2(V.Local.x, -V.Local.y);
    UV -= 0.5;
    UV = frac(float2(dot(UV, float2(V.Motion.z, -V.Motion.w)), dot(UV, V.Motion.wz)) + 0.5 + V.Motion.xy);
    uint Width, Height;
    Image.GetDimensions(Width, Height);
    // 整数のセル境界で止めて隣のコマを読まない。
    uint2 Size = uint2(Width, Height);
    uint2 Begin = uint2(V.Cell.xy * Size / V.Cell.zw);
    uint2 End = uint2((V.Cell.xy + 1) * Size / V.Cell.zw);
    uint2 Texel = min(Begin + uint2(UV * (End - Begin)), End - 1);
    float4 Pixel = Image.Load(int3(Texel, 0));
    float4 Color = V.Color * float4(LinearRGB(Pixel.rgb), Pixel.a);
    Mask.GetDimensions(Width, Height);
    Color.a *= Mask.Load(int3(uint2(UV * float2(Width, Height)), 0)).r;
    if (V.Dissolve.x >= 0)
    {
        Noise.GetDimensions(Width, Height);
        float Value = Noise.Load(int3(uint2(UV * float2(Width, Height)), 0)).r;
        if (Value < V.Dissolve.x || V.Dissolve.x >= 1)
            Color.a = 0;
        else if (Value - V.Dissolve.x < V.Dissolve.y)
            Color.rgb = V.Border.rgb;
    }
    // 正数は円形図形の複製数。角度は一周を 1 とし、局所 +X から反時計回り。
    if (V.Shape.x > 0)
    {
        float Radius = length(V.Local);
        float Edge = max(0.0001, fwidth(Radius));
        float Coverage = saturate((1 - Radius) / Edge);
        if (V.Shape.y >= 0)
        {
            Coverage *= saturate((Radius - V.Shape.y) / Edge);
        }
        else if (V.Shape.y == -1)
        {
            Coverage = saturate(1 - Radius);
        }
        float Span = V.Shape.w * V.Shape.x;
        if (Span < 1)
        {
            float Turn = atan2(V.Local.y, V.Local.x) * 0.15915494309;
            float Phase = frac((Turn - V.Shape.z) * V.Shape.x);
            Coverage *= Phase < Span ? 1.0 : 0.0;
        }
        Color.a *= Coverage;
    }
    else if (V.Shape.x == -2)
    {
        Color.a *= saturate(V.Fade);
    }
    else if (V.Shape.x == -1)
    {
        float Along = (1 + V.Local.x) * 0.5;
        float Across = abs(V.Local.y);
        Color.a *= saturate(Along / 0.76) * (0.13 * (1 - Across) + 0.87 * saturate(1 - 3 * Across));
        Color.rgb *= 1 + 0.5 * saturate((Along - 0.76) / 0.24);
    }
    return Color;
}
