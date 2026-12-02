shader_type canvas_item;
uniform float dx = 0.0;
uniform float dy = 0.0;  // Q.EXE 0x3f85c: sky source row = screen row + max(0, s16(0x83238 >> 2)) above row 100; rows pushed past 100 take the fill colour (here: sky row 100)
uniform sampler2D sky : filter_nearest, repeat_enable;
uniform bool live = false;  // --vmgpu: index picture from VM memory (main.gd vmg_sky) through the live DAC
uniform sampler2D skyi : filter_nearest, repeat_enable;
uniform sampler2D pal : source_color, filter_nearest;
uniform sampler2D stl : source_color, filter_nearest; // 12-01 FIX 13: DOS draw buffer of the shown frame (main.gd vmg_stale, op 31)
uniform bool stlon = false;
void fragment(){
	vec2 suv = vec2(fract(UV.x + dx / 320.0), dy > 0.0 && UV.y < 0.5 ? (min(floor(UV.y * 200.0) + dy, 100.0) + 0.5) / 200.0 : UV.y);
	float yy = floor(UV.y * 200.0);
	if (live && stlon && dy > 0.0 && yy < 100.0 && yy + dy >= 100.0) COLOR = vec4(texelFetch(stl, ivec2(int(floor(UV.x * 320.0)), int(yy)), 0).rgb, 1.0); // Q.EXE 0x3f85c copies sky rows only while row < 100 - dy: the rows below keep the old draw buffer
	else if (live) COLOR = vec4(texelFetch(pal, ivec2(int(texture(skyi, suv).r * 255.0 + 0.5), 0), 0).rgb, 1.0);
	else COLOR = vec4(texture(sky, suv).rgb, 1.0);
}
