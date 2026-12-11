
#include "Precomp.h"
#include "FileResource.h"

// I probably should find a less brain dead way of doing this. :)

std::string FileResource::readAllText(const std::string& filename)
{
	if (filename == "shaders/Scene.vert")
	{
		return R"(
			struct Input
			{
				uint Flags : AttrFlags;
				float3 Position : AttrPos;
				float2 TexCoord : AttrTexCoordOne;
				float2 TexCoord2 : AttrTexCoordTwo;
				float2 TexCoord3 : AttrTexCoordThree;
				float2 TexCoord4 : AttrTexCoordFour;
				float4 Color : AttrColor;
			};

			struct Output
			{
				float4 pos : SV_Position;
				uint flags : PixelFlags;
				float2 texCoord : PixelTexCoordOne;
				float2 texCoord2 : PixelTexCoordTwo;
				float2 texCoord3 : PixelTexCoordThree;
				float2 texCoord4 : PixelTexCoordFour;
				float4 color : PixelColor;
				uint hitIndex : PixelHitIndex;
				float depth : PixelDepth;
				float nearClipDistance : SV_ClipDistance0;
			};

			cbuffer Uniforms
			{
				float4x4 ObjectToProjection;
				float4 NearClip;
				uint HitIndex;
				uint Padding1, Padding2, Padding3;
			}

			Output main(Input input)
			{
				Output output;
				output.pos = mul(ObjectToProjection, float4(input.Position, 1.0));
				output.nearClipDistance = dot(NearClip, float4(input.Position, 1.0));
				output.flags = input.Flags;
				output.texCoord = input.TexCoord;
				output.texCoord2 = input.TexCoord2;
				output.texCoord3 = input.TexCoord3;
				output.texCoord4 = input.TexCoord4;
				output.color = input.Color;
				output.hitIndex = HitIndex;
				output.depth = output.pos.w;
				return output;
			}
		)";
	}
	else if (filename == "shaders/Scene.frag")
	{
		return R"(
			struct Input
			{
				float4 pos : SV_Position;
				uint flags : PixelFlags;
				float2 texCoord : PixelTexCoordOne;
				float2 texCoord2 : PixelTexCoordTwo;
				float2 texCoord3 : PixelTexCoordThree;
				float2 texCoord4 : PixelTexCoordFour;
				float4 color : PixelColor;
				uint hitIndex : PixelHitIndex;
				float depth : PixelDepth;
			};

			struct Output
			{
				float4 outColor : SV_Target0;
				uint outHitIndex : SV_Target1;
			};

			SamplerState samplerTex : register(s0);
			SamplerState samplerTexLightmap : register(s1);
			SamplerState samplerTexMacro : register(s2);
			SamplerState samplerTexDetail : register(s3);
			SamplerState samplerTexFog : register(s4);

			Texture2D tex : register(t0);
			Texture2D texLightmap : register(t1);
			Texture2D texMacro : register(t2);
			Texture2D texDetail : register(t3);
			Texture2D texFog : register(t4);

			// MMD3D11: MMOpenGL's flat colour (MMD3D11Passes.cpp)
			cbuffer MMWire : register(b1)
			{
				float4 WireColor;
			}

			float4 textureTex(float2 uv) { return tex.Sample(samplerTex, uv); }
			float4 textureMacro(float2 uv) { return texMacro.Sample(samplerTexMacro, uv); }
			float4 textureLightmap(float2 uv) { return texLightmap.Sample(samplerTexLightmap, uv); }
			float4 textureDetail(float2 uv) { return texDetail.Sample(samplerTexDetail, uv); }
			float4 textureFog(float2 uv) { return texFog.Sample(samplerTexFog, uv); }

			Output main(Input input)
			{
				Output output;

				float oneXBlending = (input.flags & 64) != 0 ? 1.0 : 2.0;

				// MMD3D11: textures as they are (MMOpenGL's look; D3D11Drv darkened
				// the low end by 3.1/255)
				float4 baseColor = textureTex(input.texCoord);

				// MMD3D11: the HUD lock's scaled HUD, as MMOpenGL draws it -
				// 256 crisp: each texel a flat square, smoothed over one screen
				// pixel at its edges (sharp bilinear); 512 text: the alpha's 0.5
				// edge anti-aliased over one screen pixel, at least the texel
				// sampled crisp, premultiplied (drawn as PF_Highlighted)
				float2 texDeriv = fwidth(input.texCoord);
				float edgeW = max(fwidth(baseColor.a), 1e-4) * 0.5;
				if ((input.flags & (256 | 512)) != 0)
				{
					float texW, texH;
					tex.GetDimensions(texW, texH);
					float2 texSize = float2(texW, texH);
					float2 texelPx = input.texCoord * texSize;
					float2 seam = floor(texelPx + 0.5);
					texelPx = seam + clamp((texelPx - seam) / max(texDeriv * texSize, 1e-5), -0.5, 0.5);
					float4 crisp = textureTex(texelPx / texSize);
					if ((input.flags & 256) != 0)
					{
						baseColor = crisp;
					}
					else
					{
						float edgeA = baseColor.a;
						float edgeCover = smoothstep(0.5 - edgeW, 0.5 + edgeW, edgeA);
						float3 rgb = baseColor.rgb;
						if (crisp.a > edgeCover)
						{
							edgeCover = crisp.a;
							edgeA = crisp.a;
							rgb = crisp.rgb;
						}
						baseColor = float4(clamp(rgb / max(edgeA, 1e-3), 0.0, 1.0) * edgeCover, edgeCover);
					}
				}
				output.outColor = baseColor * input.color;

				if ((input.flags & 2) != 0) // Macro texture
				{
					output.outColor.rgb *= textureMacro(input.texCoord3).rgb;
				}

				if ((input.flags & 1) != 0) // Lightmap
				{
					output.outColor.rgb *= textureLightmap(input.texCoord2).rgb * oneXBlending;
				}

				if ((input.flags & 4) != 0) // Detail texture
				{
					// MMD3D11: MMOpenGL's detail texture: x2 (neutral at
					// 128), fading out by 380 units, DetailMax layers each
					// 4.223 times finer and fading 4.223 times sooner
					float fade = min(input.depth * (1.0 / 380.0), 1.0);
					float3 detailColor = lerp(textureDetail(input.texCoord4).rgb * 2.0039, float3(1.0, 1.0, 1.0), fade);
					#if defined(DETAIL_LAYERS_2) || defined(DETAIL_LAYERS_3)
					fade = min(fade * 4.223, 1.0);
					detailColor *= lerp(textureDetail(input.texCoord4 * 4.223).rgb * 2.0039, float3(1.0, 1.0, 1.0), fade);
					#endif
					#if defined(DETAIL_LAYERS_3)
					fade = min(fade * 4.223, 1.0);
					detailColor *= lerp(textureDetail(input.texCoord4 * 17.833729).rgb * 2.0039, float3(1.0, 1.0, 1.0), fade);
					#endif
					output.outColor.rgb *= detailColor;
				}

				if ((input.flags & 8) != 0) // Fog map
				{
					// MMD3D11: own slot, at the lightmap's UVs (flag 128) or the detail ones
					float4 fogcolor = textureFog((input.flags & 128) != 0 ? input.texCoord2 : input.texCoord4);
					output.outColor.rgb = fogcolor.rgb + output.outColor.rgb * (1.0 - fogcolor.a);
				}
				else if ((input.flags & 16) != 0) // Fog color
				{
					float4 fogcolor = float4(input.texCoord2, input.texCoord3);
					output.outColor.rgb = fogcolor.rgb + output.outColor.rgb * (1.0 - fogcolor.a);
				}

				#if defined(ALPHATEST)
				if (output.outColor.a < 0.5) discard;
				#endif

				output.outColor = clamp(output.outColor, 0.0, 1.0);

				// MMD3D11: MMOpenGL's flat colour override. WireColor.w: 1 the
				// colour, 2 the colour with alpha 0, 3 drawn with alpha 1,
				// 4 drawn with alpha the brightest channel, 5 x where the draw
				// covers the pixel (by alpha, or y 2 by brightness), else
				// nothing; 6 the texture's dim parts dropped (the stencil's
				// tagging draw, MMD3D11Passes.cpp)
				if (WireColor.w > 5.5)
				{
					if (max(baseColor.r, max(baseColor.g, baseColor.b)) < 0.25) discard;
				}
				else if (WireColor.w > 4.5)
				{
					float cover = WireColor.y > 1.5 ? max(output.outColor.r, max(output.outColor.g, output.outColor.b)) : output.outColor.a;
					if (cover < 0.25) discard;
					output.outColor = float4(WireColor.x, 0.0, 0.0, 1.0);
				}
				else if (WireColor.w > 2.5)
				{
					output.outColor.a = WireColor.w > 3.5 ? max(output.outColor.r, max(output.outColor.g, output.outColor.b)) : 1.0;
				}
				else if (WireColor.w > 0.5)
				{
					output.outColor.rgb = WireColor.rgb;
					if (WireColor.w > 1.5) output.outColor.a = 0.0;
				}

				output.outHitIndex = input.hitIndex;
				return output;
			}
		)";
	}
	else if (filename == "shaders/PPStep.vert")
	{
		return R"(
			struct Input
			{
				float2 pos : AttrPos;
			};

			struct Output
			{
				float4 pos : SV_Position;
				float2 texCoord : PixelTexCoord;
			};

			Output main(Input input)
			{
				Output output;
				output.pos = float4(input.pos, 0.0, 1.0);
				output.texCoord = input.pos * 0.5 + 0.5;
				return output;
			}
		)";
	}
	else if (filename == "shaders/Present.frag")
	{
		return R"(
			struct Input
			{
				float4 fragCoord : SV_Position;
				float2 texCoord : PixelTexCoord;
			};

			struct Output
			{
				float4 outColor : SV_Target;
			};

			cbuffer PresentPushConstants
			{
				float4 GammaCorrection;
				float4 GradeA;
				float4 GradeB;
				float4 GradeC;
			}

			SamplerState samplerTex
			{
				Filter = MIN_MAG_MIP_LINEAR;
				AddressU = Clamp;
				AddressV = Clamp;
			};

			Texture2D tex;


			#if defined(GAMMA_MODE_D3D9)

			float3 gammaCorrect(float3 c)
			{
				return pow(c, GammaCorrection.xyz);
			}

			#elif defined(GAMMA_MODE_XOPENGL)

			// Returns maximum of first 3 components
			float max3( float3 v)
			{
				return max(max(v.x, v.y), v.z);
			}
			float max3( float4 v)
			{
				return max(max(v.x, v.y), v.z);
			}

			// Returns square of argument
			float square_f( float f)
			{
				return f*f;
			}

			float3 gammaCorrect(float3 c)
			{
				c = clamp(c, 0.0, 1.0); // XOpenGLDrv doesn't use a half-float scene buffer

				if (GammaCorrection.w > 1.0)
				{
					// Obtains a multiplier required to offset value according to the following
					// formula: ((1 - (2 * value - 1)^2) * 0.25)
					// It has the shape of a parabola with roots in 0,1 and maximum at f(x=0.5)=0.25
					float CCValue = max(max3(c), 0.001);
					float CC = (1.0 - square_f(2.0 * CCValue - 1.0)) * 0.25  * (GammaCorrection.w - 1.0);
					c = clamp( c * ((CCValue+CC) / CCValue), 0.0, 1.0);
				}
				else if (GammaCorrection.w < 1.0)
				{
					// Downscale brightness
					c *= GammaCorrection.w;
				}

				return pow(c, GammaCorrection.xyz);
			}

			#endif


			Output main(Input input)
			{
				Output output;
				// MMD3D11: no dither (MMOpenGL's look)
				float3 color = gammaCorrect(tex.Sample(samplerTex, input.texCoord).rgb);

				// MMD3D11: MMOpenGL's colour grade (MM_Grade.cpp), in linear light,
				// after brightness and gamma (MOVIEVIEW 2: not on the left half)
				if (GradeA.w > 0.5 && !(GradeC.w > 0.5 && input.fragCoord.x < GradeC.x * 0.5))
				{
					const float3 Luma = float3(0.2126, 0.7152, 0.0722);
					float3 L = pow(clamp(color, 0.0, 1.0), 2.2);
					L *= exp2(GradeA.x) * GradeB.rgb;
					L = 0.18 * pow(max(L, 0.0) / 0.18, GradeA.y);
					float Y = dot(L, Luma);
					float MaxL = max(max(L.r, L.g), L.b);
					float Sat = max(MaxL - min(L.r, min(L.g, L.b)), 0.0) / max(MaxL, 1e-5);
					float S = GradeA.z * (1.0 + GradeC.z * (1.0 - clamp(Sat, 0.0, 1.0)));
					L = max(Y + (L - Y) * S, 0.0);
					color = pow(clamp(L, 0.0, 1.0), 1.0 / 2.2);
				}

				output.outColor = float4(color, 1.0f);
				return output;
			}
		)";
	}
	else if (filename == "shaders/HitResolve.frag")
	{
		return R"(
			struct Input
			{
				float4 fragCoord : SV_Position;
				float2 texCoord : PixelTexCoord;
			};

			struct Output
			{
				uint outHitIndex : SV_Target;
			};

			Texture2DMS<uint> tex;

			Output main(Input input)
			{
				Output output;
				output.outHitIndex = tex.Load(int2(input.fragCoord.xy), 0);
				return output;
			}
		)";
	}

	return {};
}
