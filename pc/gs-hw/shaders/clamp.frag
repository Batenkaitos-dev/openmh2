#version 450
// After draws that only add to the frame: what went over the colour's 255 is brought back to it (the card takes the lesser of the two). CC0 1.0.
layout(push_constant) uniform P { vec4 most; } p;
layout(location = 0) out vec4 o;
void main() { o = p.most; }
