#version 330 core
in vec2 uv;
uniform sampler2D foreground;
uniform sampler2D photo;
uniform vec4 crop;
uniform vec4 base;
uniform float brightness;
uniform int passMode; // 0 solid, 1 image, 2 transparent, 3 preview
out vec4 color;
void main() {
    vec4 fg=texture(foreground,uv);
    if(passMode==2) { color=fg; return; }
    vec3 bg=base.rgb;
    if(passMode==1) {
        vec2 p=(vec2(uv.x,1.0-uv.y)-0.5-crop.zw)*crop.xy+0.5;
        vec4 texel=texture(photo,p);
        if(all(greaterThanEqual(p,vec2(0))) && all(lessThanEqual(p,vec2(1))))
            bg=mix(bg,clamp(texel.rgb*brightness,0.0,1.0),texel.a);
    } else if(passMode==3) {
        vec2 grid=floor(gl_FragCoord.xy/16.0);
        bg=vec3(mix(0.22,0.33,mod(grid.x+grid.y,2.0)));
    }
    color=vec4(fg.rgb+bg*(1.0-fg.a),1.0);
}
