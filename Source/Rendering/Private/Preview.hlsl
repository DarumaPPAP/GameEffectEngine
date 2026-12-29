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
};

Plane PlaneVS(uint Id : SV_VertexID, float4 CenterX : ATTRIB0, float4 YDepth : ATTRIB1,
              float4 Shape : ATTRIB2, float4 Color : ATTRIB3)
{
    Plane V;
    V.Local = float2(Id & 1, Id >> 1) * 2.0 - 1.0;
    float W = 1 + dot(V.Local, YDepth.zw);
    V.Position = float4(CenterX.xy + CenterX.zw * V.Local.x + YDepth.xy * V.Local.y, 0.5 * W, W);
    V.Shape = Shape;
    V.Color = Color;
    return V;
}

float4 PlanePS(Plane V) : SV_Target
{
    float4 Color = V.Color;
    float Radius = length(V.Local);
    float Edge = max(0.0001, fwidth(Radius));
    if (V.Shape.x == 1)
    {
        Color.a *= saturate(1 - Radius);
    }
    else if (V.Shape.x == 2)
    {
        Color.a *= saturate((1 - Radius) / Edge) * saturate((Radius - V.Shape.y) / Edge);
    }
    else if (V.Shape.x == 3)
    {
        float Along = (1 + V.Local.x) * 0.5;
        float Across = abs(V.Local.y);
        Color.a *= saturate(Along / 0.76) * (0.13 * (1 - Across) + 0.87 * saturate(1 - 3 * Across));
        Color.rgb *= 1 + 0.5 * saturate((Along - 0.76) / 0.24);
    }
    return Color;
}
