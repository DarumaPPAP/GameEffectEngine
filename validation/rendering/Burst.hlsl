// 1層・周期0・平面領域・上向き一括発生の検証。時刻と寿命は相対ナノ秒。
cbuffer Parameters
{
    uint Candidates;
    uint Time;
    uint Start;
    uint Lifetime;
    uint Seed;
    uint Capacity;
    uint VariableLife;
    uint Groups;
    float4 Tint;
};

struct Particle
{
    float2 Position;
    uint Ordinal;
    uint Birth;
    float4 Color;
};

#ifdef GEE_COMPUTE
RWStructuredBuffer<uint> Counts;
StructuredBuffer<uint> GroupCounts;
RWStructuredBuffer<uint> Offsets;
StructuredBuffer<uint> GroupOffsets;
RWByteAddressBuffer Arguments;
RWStructuredBuffer<Particle> OutputParticles;

uint Append(uint Hash, uint Byte)
{
    return (Hash ^ Byte) * 16777619u;
}

// M1の整数と区切りの並びを揃える。
uint Number(uint Hash, uint Value)
{
    uint Divisor = 1;
    while (Value / Divisor >= 10u)
    {
        Divisor *= 10u;
    }
    while (Divisor != 0u)
    {
        Hash = Append(Hash, 48u + Value / Divisor % 10u);
        Divisor /= 10u;
    }
    return Append(Hash, 47u);
}

uint ParticleHash(uint Id)
{
    // 層IDは "m"。
    uint Hash = Append(Append(Number(2166136261u, Seed), 109u), 47u);
    // 周期0を区切り付きの "0/" として追加。
    return Number(Append(Append(Hash, 48u), 47u), Id);
}

uint SampleLifetime(uint Id)
{
    // life/0。可変試験は0.25～0.5秒、範囲内の刻みは整数で四捨五入する。
    uint H = ParticleHash(Id);
    H = Append(Append(Append(Append(H, 108), 105), 102), 101);
    uint R = Append(Append(H, 47), 48) >> 8;
    // 250000000 / 2^24 = 14 + 118117 / 131072。積を分割して32ビットに収める。
    uint Upper = (R >> 10) * 118117u;
    uint Lower = ((Upper & 127u) << 10) + (R & 1023u) * 118117u;
    uint Delta = R * 14u + (Upper >> 7) + ((Lower + 65536u) >> 17);
    return 250000000u + Delta;
}

uint IsLive(uint Id)
{
    uint Live = 0;
    if (Id < Candidates && Time >= Start && Candidates <= Capacity)
    {
        uint Life = Lifetime;
        if (VariableLife != 0)
        {
            Life = SampleLifetime(Id);
        }
        Live = Time - Start < Life ? 1u : 0u;
    }
    return Live;
}

groupshared uint Sums[256];

uint Inclusive(uint Lane, uint Value)
{
    Sums[Lane] = Value;
    GroupMemoryBarrierWithGroupSync();
    [unroll]
    for (uint Step = 1; Step < 256; Step *= 2)
    {
        uint Other = 0;
        if (Lane >= Step)
        {
            Other = Sums[Lane - Step];
        }
        GroupMemoryBarrierWithGroupSync();
        Sums[Lane] += Other;
        GroupMemoryBarrierWithGroupSync();
    }
    return Sums[Lane];
}

[numthreads(256, 1, 1)]
void CountCS(uint3 Id : SV_DispatchThreadID, uint3 Group : SV_GroupID, uint Lane : SV_GroupIndex)
{
    uint Sum = Inclusive(Lane, IsLive(Id.x));
    if (Lane == 255)
    {
        Counts[Group.x] = Sum;
    }
}

// 検証の最大391群を順に走査。0件・超過時も引数全体を書き換える。
[numthreads(1, 1, 1)]
void PrefixCS()
{
    uint Total = 0;
    for (uint I = 0; I < Groups; ++I)
    {
        Offsets[I] = Total;
        Total += GroupCounts[I];
    }
    Arguments.Store4(0, uint4(4, Total, 0, 0));
    Arguments.Store(16, Candidates > Capacity ? 1u : 0u);
}

[numthreads(256, 1, 1)]
void ScatterCS(uint3 Id : SV_DispatchThreadID, uint3 Group : SV_GroupID, uint Lane : SV_GroupIndex)
{
    uint Live = IsLive(Id.x);
    uint End = Inclusive(Lane, Live);
    if (Live == 0)
    {
        return;
    }
    // region/0 と region/1。第2成分はM1と同じ混合を行う。
    uint H = ParticleHash(Id.x);
    H = Append(Append(Append(H, 114), 101), 103);
    H = Append(Append(Append(Append(H, 105), 111), 110), 47);
    uint X = Append(H, 48);
    uint Y = Append(H, 49);
    Y = (Y ^ (Y >> 16)) * 0x85ebca6bu;
    Y = (Y ^ (Y >> 13)) * 0xc2b2ae35u;
    Y ^= Y >> 16;
    Particle P;
    P.Position = (float2(X >> 8, Y >> 8) / 16777216.0 - 0.5) * float2(1.6, 1.2);
    P.Position.y += (Time - Start) * 0.5e-9;
    P.Ordinal = Id.x;
    P.Birth = Start;
    P.Color = Tint;
    OutputParticles[GroupOffsets[Group.x] + End - 1] = P;
}

#else
struct Vertex
{
    float4 Position : SV_Position;
    float2 UV : TEXCOORD0;
    float4 Color : COLOR0;
};

Vertex Plane(uint Index, float2 Center, float Size, float4 Color)
{
    Vertex V;
    V.UV = float2(Index & 1, Index >> 1);
    V.Position = float4(Center + (V.UV - 0.5) * float2(2, -2) * Size, 0.5, 1);
    V.Color = Color;
    return V;
}

StructuredBuffer<Particle> Particles;

Vertex BurstVS(uint Index : SV_VertexID, uint Instance : SV_InstanceID)
{
    Particle P = Particles[Instance];
    return Plane(Index, P.Position, 0.015, P.Color);
}

// 通番の異なる2粒を同じ位置に重ね、バッファ順が実際の通常合成に反映されるか試す。
Vertex OrderVS(uint Index : SV_VertexID, uint Instance : SV_InstanceID)
{
    float4 Color = Particles[Instance].Ordinal == 0 ? float4(1, 0, 0, 0.5) : float4(0, 0, 1, 0.5);
    return Plane(Index, 0, 1, Color);
}

Vertex ScreenVS(uint Index : SV_VertexID)
{
    return Plane(Index, 0, 1, 1);
}

float4 ParticlePS(Vertex V) : SV_Target
{
    return V.Color;
}

float4 CornersPS(Vertex V) : SV_Target
{
    return float4(step(0.5, V.UV), 0.25, 1);
}

float4 SolidPS(Vertex V) : SV_Target
{
    return Tint;
}

Texture2D<float4> Image;
float4 PresentPS(Vertex V) : SV_Target
{
    return Image.Load(int3(int2(V.Position.xy), 0));
}
#endif
