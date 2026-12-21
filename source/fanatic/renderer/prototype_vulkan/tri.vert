#version 450
// Protótipo Fanatic Renderer: quad instanciado (posição por vértice + dados por instância).
layout(location = 0) in vec2 in_pos;
layout(location = 1) in vec2 in_offset;
layout(location = 2) in float in_scale;
layout(location = 3) in vec3 in_color;
layout(location = 0) out vec3 v_color;
void main()
{
  gl_Position = vec4(in_pos * in_scale + in_offset, 0.0, 1.0);
  v_color = in_color;
}
