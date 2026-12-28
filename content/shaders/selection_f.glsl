#version 430 core

layout(location = 0) noperspective in vec2 vTexCoords;

layout(location = 0) out vec4 fColor;

uniform int uWorldRotation;

uniform int uSpriteID;
uniform int uRotation;
uniform bool uValid;
uniform int uZone; // 0 cursor, 1 farm zone, 2 defend position, 3 patrol area, 4 gathering place, 5 mining reserve, 6 its mined part

uniform sampler2DArray uTexture[32];


vec4 getTexel( uint spriteID, uint rot, uint animFrame )
{
	uint absoluteId = ( spriteID + animFrame ) * 4;
	uint tex = absoluteId / 2048;
	uint localBaseId = absoluteId % 2048;
	uint localID = localBaseId + rot;
	
	ivec3 samplePos = ivec3( vTexCoords.x * 32, vTexCoords.y * 64, localID);

	// Need to unroll each access to texelFetch with a different element from uTexture into a distinct instruction
	// Otherwise we are triggering a bug on AMD GPUs, where threads start sampling from the wrong texture
	#define B(X) case X: return texelFetch( uTexture[X], samplePos, 0);
	#define C(X) B(X) B(X+1) B(X+2) B(X+3)
	#define D(X) C(X) C(X+4) C(X+8) C(X+12)
	switch(tex)
	{
		D(0)
		D(16)
	}
	#undef D
	#undef C
	#undef B
}

void main()
{
	int rot = ( uRotation + uWorldRotation ) % 4;
	
	vec4 texel = vec4(0.0);
	
	texel = getTexel( uSpriteID, rot, 0 );
	
	
			
	// Keep the sprite silhouette while making the selected area easy to see.
	vec3 highlight = uValid ? vec3( 1.0, 0.78, 0.08 ) : vec3( 1.0, 0.18, 0.12 );
	if ( uZone == 1 ) highlight = vec3( 0.35, 0.80, 0.30 );
	if ( uZone == 2 ) highlight = vec3( 0.30, 0.60, 1.00 );
	if ( uZone == 3 ) highlight = vec3( 0.75, 0.45, 0.95 );
	if ( uZone == 4 ) highlight = vec3( 1.00, 0.70, 0.20 );
	if ( uZone >= 5 ) highlight = vec3( 0.30, 0.85, 0.85 );
	texel.rgb = mix( texel.rgb, highlight, 0.78 );
	texel.a *= uZone == 0 ? 0.65 : 0.35;
	if( texel.a < 0.05 )
	{
		discard;
	}
	
	
	
	fColor = texel;
}
