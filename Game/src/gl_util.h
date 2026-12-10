// Zumiez - small GL helpers.
#pragma once
#include <GLES3/gl3.h>
#include <android/log.h>
#include <string>

#define ZLOG(...) __android_log_print(ANDROID_LOG_INFO, "Zumiez", __VA_ARGS__)
#define ZERR(...) __android_log_print(ANDROID_LOG_ERROR, "Zumiez", __VA_ARGS__)

inline GLuint CompileShader(GLenum type, const char* src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; glGetShaderInfoLog(s, sizeof log, nullptr, log); ZERR("shader: %s", log); }
    return s;
}
inline GLuint LinkProgram(const char* vs, const char* fs)
{
    GLuint p = glCreateProgram();
    GLuint a = CompileShader(GL_VERTEX_SHADER, vs), b = CompileShader(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, a); glAttachShader(p, b);
    glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2048]; glGetProgramInfoLog(p, sizeof log, nullptr, log); ZERR("link: %s", log); }
    glDeleteShader(a); glDeleteShader(b);
    return p;
}
