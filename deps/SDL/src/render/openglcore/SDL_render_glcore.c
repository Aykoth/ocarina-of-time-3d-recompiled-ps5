/*
  Simple DirectMedia Layer
  Copyright (C) 1997-2025 Sam Lantinga <slouken@libsdl.org>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.

  ALTERED SOURCE VERSION: not part of SDL. Derived in 2026 from SDL 2.30.12
  src/render/opengles2/ (command queue, vertex layout, YUV constants) and
  src/render/opengl/ (desktop formats) for desktop OpenGL 3.3+ Core contexts.
*/
#include "../../SDL_internal.h"

#if SDL_VIDEO_RENDER_OGL_CORE && !defined(SDL_RENDER_DISABLED)

#include <stddef.h>
#include "../../video/SDL_sysvideo.h" /* For SDL_RecreateWindow */
#include "SDL_hints.h"
#include "SDL_opengl.h"
#include "../SDL_sysrender.h"

#define GL_PROCS(X) \
    X(void, glActiveTexture, (GLenum)) \
    X(void, glAttachShader, (GLuint, GLuint)) \
    X(void, glBindBuffer, (GLenum, GLuint)) \
    X(void, glBindFramebuffer, (GLenum, GLuint)) \
    X(void, glBindTexture, (GLenum, GLuint)) \
    X(void, glBindVertexArray, (GLuint)) \
    X(void, glBlendEquationSeparate, (GLenum, GLenum)) \
    X(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
    X(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
    X(void, glBufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *)) \
    X(GLenum, glCheckFramebufferStatus, (GLenum)) \
    X(void, glClear, (GLbitfield)) \
    X(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void, glCompileShader, (GLuint)) \
    X(GLuint, glCreateProgram, (void)) \
    X(GLuint, glCreateShader, (GLenum)) \
    X(void, glDeleteBuffers, (GLsizei, const GLuint *)) \
    X(void, glDeleteFramebuffers, (GLsizei, const GLuint *)) \
    X(void, glDeleteProgram, (GLuint)) \
    X(void, glDeleteShader, (GLuint)) \
    X(void, glDeleteTextures, (GLsizei, const GLuint *)) \
    X(void, glDeleteVertexArrays, (GLsizei, const GLuint *)) \
    X(void, glDisable, (GLenum)) \
    X(void, glDisableVertexAttribArray, (GLuint)) \
    X(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
    X(void, glEnable, (GLenum)) \
    X(void, glEnableVertexAttribArray, (GLuint)) \
    X(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(void, glGenBuffers, (GLsizei, GLuint *)) \
    X(void, glGenFramebuffers, (GLsizei, GLuint *)) \
    X(void, glGenTextures, (GLsizei, GLuint *)) \
    X(void, glGenVertexArrays, (GLsizei, GLuint *)) \
    X(GLenum, glGetError, (void)) \
    X(void, glGetIntegerv, (GLenum, GLint *)) \
    X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(void, glGetProgramiv, (GLuint, GLenum, GLint *)) \
    X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(void, glGetShaderiv, (GLuint, GLenum, GLint *)) \
    X(GLint, glGetUniformLocation, (GLuint, const GLchar *)) \
    X(void, glLinkProgram, (GLuint)) \
    X(void, glPixelStorei, (GLenum, GLint)) \
    X(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
    X(void, glScissor, (GLint, GLint, GLsizei, GLsizei)) \
    X(void, glShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
    X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(void, glTexParameteri, (GLenum, GLenum, GLint)) \
    X(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    X(void, glUniform1i, (GLint, GLint)) \
    X(void, glUniform3fv, (GLint, GLsizei, const GLfloat *)) \
    X(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void, glUniformMatrix3fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    X(void, glUseProgram, (GLuint)) \
    X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    X(void, glViewport, (GLint, GLint, GLsizei, GLsizei))

/* Neighbouring textured commands share one draw when they differ only in the
   texture: each vertex names its texture unit. GL 3.3 guarantees 16 units.
   "1" turns this off. */
#define GLCORE_MAX_UNITS 16
#define GLCORE_HINT_BATCH_TEXTURES "SDL_GLCORE_BATCH_TEXTURES"

/* An SDL_Vertex plus the texture unit, used by every textured command. */
typedef struct
{
    SDL_Vertex v;
    float unit;
} GLCORE_TexVertex;

typedef enum
{
    PROG_SOLID,
    PROG_TEXTURE,
    PROG_MULTI, /* PROG_TEXTURE with up to GLCORE_MAX_UNITS textures */
    PROG_YUV, /* three planes */
    PROG_NV,  /* NV12, and NV21 through a swizzle on the chroma plane */
    PROG_COUNT
} GLCORE_ProgramId;

typedef struct
{
    GLuint id;
    GLint xform, yuv_offset, yuv_matrix;
} GLCORE_Program;

typedef struct
{
    /* 0: colour or Y, 1: U or interleaved UV, 2: V */
    GLuint tex[3];
    int planes;
    GLCORE_ProgramId prog;
    GLenum format, type; /* upload format of plane 0 */
    GLuint fbo;          /* render targets only */
    void *pixels;        /* streaming textures only */
    int pitch;
    SDL_Rect locked;
} GLCORE_TextureData;

typedef struct
{
    SDL_GLContext context;
#define X(ret, name, args) ret (APIENTRY *name) args;
    GL_PROCS(X)
#undef X
    GLuint window_framebuffer;
    GLuint vao;
    /* cycled, so the GPU has time with the data before it is replaced */
    GLuint vbo[8];
    size_t vbo_size[8];
    int vbo_index;
    GLCORE_Program programs[PROG_COUNT];

    /* State inside one RunCommandQueue. Reset at its start, so GL calls the
       application makes between flushes cannot leave this cache stale. */
    SDL_Rect viewport;
    SDL_bool viewport_dirty;
    SDL_Rect cliprect;
    SDL_bool cliprect_enabled;
    SDL_bool cliprect_dirty;
    SDL_Texture *texture;
    SDL_bool texcoords;
    SDL_bool units;
    int max_units;
    SDL_BlendMode blend;
    int program;
    SDL_bool xform_dirty;
    int out_h;
} GLCORE_RenderData;

static const char VERTEX_SHADER[] =
    "#version 330 core\n"
    "layout(location = 0) in vec2 a_position;\n"
    "layout(location = 1) in vec4 a_color;\n"
    "layout(location = 2) in vec2 a_texcoord;\n"
    "uniform vec4 u_xform;\n" /* scale.xy, offset.xy */
    "out vec4 v_color;\n"
    "out vec2 v_texcoord;\n"
    "void main()\n"
    "{\n"
    "    v_color = a_color;\n"
    "    v_texcoord = a_texcoord;\n"
    "    gl_Position = vec4(a_position * u_xform.xy + u_xform.zw, 0.0, 1.0);\n"
    "}\n";

static const char VERTEX_SHADER_MULTI[] =
    "#version 330 core\n"
    "layout(location = 0) in vec2 a_position;\n"
    "layout(location = 1) in vec4 a_color;\n"
    "layout(location = 2) in vec2 a_texcoord;\n"
    "layout(location = 3) in float a_unit;\n"
    "uniform vec4 u_xform;\n"
    "out vec4 v_color;\n"
    "out vec2 v_texcoord;\n"
    "flat out int v_unit;\n"
    "void main()\n"
    "{\n"
    "    v_color = a_color;\n"
    "    v_texcoord = a_texcoord;\n"
    "    v_unit = int(a_unit + 0.5);\n"
    "    gl_Position = vec4(a_position * u_xform.xy + u_xform.zw, 0.0, 1.0);\n"
    "}\n";

#define FRAGMENT_HEAD \
    "#version 330 core\n" \
    "in vec4 v_color;\n" \
    "in vec2 v_texcoord;\n" \
    "layout(location = 0) out vec4 o_color;\n"

#define FRAGMENT_YUV_HEAD \
    FRAGMENT_HEAD \
    "uniform sampler2D u_tex0;\n" \
    "uniform sampler2D u_tex1;\n" \
    "uniform sampler2D u_tex2;\n" \
    "uniform vec3 u_yuv_offset;\n" \
    "uniform mat3 u_yuv_matrix;\n"

static const char *const FRAGMENT_SHADERS[PROG_COUNT] = {
    FRAGMENT_HEAD
    "void main() { o_color = v_color; }\n",

    FRAGMENT_HEAD
    "uniform sampler2D u_tex0;\n"
    "void main() { o_color = texture(u_tex0, v_texcoord) * v_color; }\n",

    /* Textures have one level, so level 0 is what texture() reads; it needs no
       derivatives, which are undefined inside this switch. */
#define UNIT(n) "    case " #n ": c = textureLod(u_tex[" #n "], v_texcoord, 0.0); break;\n"
    FRAGMENT_HEAD
    "flat in int v_unit;\n"
    "uniform sampler2D u_tex[16];\n"
    "void main()\n"
    "{\n"
    "    vec4 c;\n"
    "    switch (v_unit) {\n"
    UNIT(1) UNIT(2) UNIT(3) UNIT(4) UNIT(5) UNIT(6) UNIT(7) UNIT(8)
    UNIT(9) UNIT(10) UNIT(11) UNIT(12) UNIT(13) UNIT(14) UNIT(15)
    "    default: c = textureLod(u_tex[0], v_texcoord, 0.0); break;\n"
    "    }\n"
    "    o_color = c * v_color;\n"
    "}\n",
#undef UNIT

    FRAGMENT_YUV_HEAD
    "void main()\n"
    "{\n"
    "    vec3 yuv = vec3(texture(u_tex0, v_texcoord).r,\n"
    "                    texture(u_tex1, v_texcoord).r,\n"
    "                    texture(u_tex2, v_texcoord).r);\n"
    "    o_color = vec4(u_yuv_matrix * (yuv + u_yuv_offset), 1.0) * v_color;\n"
    "}\n",

    FRAGMENT_YUV_HEAD
    "void main()\n"
    "{\n"
    "    vec3 yuv = vec3(texture(u_tex0, v_texcoord).r,\n"
    "                    texture(u_tex1, v_texcoord).rg);\n"
    "    o_color = vec4(u_yuv_matrix * (yuv + u_yuv_offset), 1.0) * v_color;\n"
    "}\n"
};

/* Indexed by SDL_YUV_CONVERSION_MODE: JPEG, BT601, BT709. Column-major. */
static const struct
{
    GLfloat offset[3];
    GLfloat matrix[9];
} YUV_CONSTANTS[3] = {
    { { 0.0f, -0.501960814f, -0.501960814f },
      { 1.0f, 1.0f, 1.0f, 0.0f, -0.3441f, 1.772f, 1.402f, -0.7141f, 0.0f } },
    { { -0.0627451017f, -0.501960814f, -0.501960814f },
      { 1.1644f, 1.1644f, 1.1644f, 0.0f, -0.3918f, 2.0172f, 1.596f, -0.813f, 0.0f } },
    { { -0.0627451017f, -0.501960814f, -0.501960814f },
      { 1.1644f, 1.1644f, 1.1644f, 0.0f, -0.2132f, 2.1124f, 1.7927f, -0.5329f, 0.0f } }
};

static int LoadFunctions(GLCORE_RenderData *data)
{
#define X(ret, name, args)                                                              \
    *(void **)&data->name = SDL_GL_GetProcAddress(#name);                               \
    if (!data->name) {                                                                  \
        return SDL_SetError("Couldn't load GL function %s: %s", #name, SDL_GetError()); \
    }
    GL_PROCS(X)
#undef X
    return 0;
}

static int GLCORE_ActivateRenderer(SDL_Renderer *renderer)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    if (SDL_GL_GetCurrentContext() != data->context) {
        return SDL_GL_MakeCurrent(renderer->window, data->context);
    }
    return 0;
}

/* Bounded: glGetError never returns GL_NO_ERROR once a context is lost. */
static void ClearErrors(GLCORE_RenderData *data)
{
    int i;
    for (i = 0; i < 16 && data->glGetError() != GL_NO_ERROR; ++i) {
    }
}

static int CheckError(GLCORE_RenderData *data, const char *what)
{
    const GLenum error = data->glGetError();
    if (error == GL_NO_ERROR) {
        return 0;
    }
    ClearErrors(data);
    return SDL_SetError("%s: GL error 0x%04X", what, error);
}

static GLuint CompileShader(GLCORE_RenderData *data, GLenum type, const char *source)
{
    GLint ok = GL_FALSE;
    const GLuint id = data->glCreateShader(type);
    data->glShaderSource(id, 1, &source, NULL);
    data->glCompileShader(id);
    data->glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        data->glGetShaderInfoLog(id, sizeof(log), NULL, log);
        data->glDeleteShader(id);
        SDL_SetError("Shader compile failed: %s", log);
        return 0;
    }
    return id;
}

static int CreateProgram(GLCORE_RenderData *data, GLCORE_ProgramId which)
{
    static const char *const samplers[3] = { "u_tex0", "u_tex1", "u_tex2" };
    GLCORE_Program *p = &data->programs[which];
    GLint ok = GL_FALSE;
    GLuint vs, fs, id;
    int i;

    if (p->id) {
        return 0;
    }
    vs = CompileShader(data, GL_VERTEX_SHADER, which == PROG_MULTI ? VERTEX_SHADER_MULTI : VERTEX_SHADER);
    if (!vs) {
        return -1;
    }
    fs = CompileShader(data, GL_FRAGMENT_SHADER, FRAGMENT_SHADERS[which]);
    if (!fs) {
        data->glDeleteShader(vs);
        return -1;
    }
    id = data->glCreateProgram();
    data->glAttachShader(id, vs);
    data->glAttachShader(id, fs);
    data->glLinkProgram(id);
    data->glDeleteShader(vs); /* freed with the program */
    data->glDeleteShader(fs);
    data->glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        data->glGetProgramInfoLog(id, sizeof(log), NULL, log);
        data->glDeleteProgram(id);
        return SDL_SetError("Program link failed: %s", log);
    }
    p->id = id;
    p->xform = data->glGetUniformLocation(id, "u_xform");
    p->yuv_offset = data->glGetUniformLocation(id, "u_yuv_offset");
    p->yuv_matrix = data->glGetUniformLocation(id, "u_yuv_matrix");
    data->glUseProgram(id);
    for (i = 0; i < 3; ++i) {
        const GLint location = data->glGetUniformLocation(id, samplers[i]);
        if (location != -1) {
            data->glUniform1i(location, i);
        }
    }
    for (i = 0; which == PROG_MULTI && i < GLCORE_MAX_UNITS; ++i) {
        char name[16];
        SDL_snprintf(name, sizeof(name), "u_tex[%d]", i);
        data->glUniform1i(data->glGetUniformLocation(id, name), i); /* -1 is ignored */
    }
    data->program = -1;
    return 0;
}

static int GLCORE_GetOutputSize(SDL_Renderer *renderer, int *w, int *h)
{
    SDL_GL_GetDrawableSize(renderer->window, w, h);
    return 0;
}

static GLenum GetBlendFunc(SDL_BlendFactor factor)
{
    switch (factor) {
    case SDL_BLENDFACTOR_ZERO: return GL_ZERO;
    case SDL_BLENDFACTOR_ONE: return GL_ONE;
    case SDL_BLENDFACTOR_SRC_COLOR: return GL_SRC_COLOR;
    case SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR: return GL_ONE_MINUS_SRC_COLOR;
    case SDL_BLENDFACTOR_SRC_ALPHA: return GL_SRC_ALPHA;
    case SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA: return GL_ONE_MINUS_SRC_ALPHA;
    case SDL_BLENDFACTOR_DST_COLOR: return GL_DST_COLOR;
    case SDL_BLENDFACTOR_ONE_MINUS_DST_COLOR: return GL_ONE_MINUS_DST_COLOR;
    case SDL_BLENDFACTOR_DST_ALPHA: return GL_DST_ALPHA;
    case SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA: return GL_ONE_MINUS_DST_ALPHA;
    default: return GL_INVALID_ENUM;
    }
}

static GLenum GetBlendEquation(SDL_BlendOperation operation)
{
    switch (operation) {
    case SDL_BLENDOPERATION_ADD: return GL_FUNC_ADD;
    case SDL_BLENDOPERATION_SUBTRACT: return GL_FUNC_SUBTRACT;
    case SDL_BLENDOPERATION_REV_SUBTRACT: return GL_FUNC_REVERSE_SUBTRACT;
    case SDL_BLENDOPERATION_MINIMUM: return GL_MIN;
    case SDL_BLENDOPERATION_MAXIMUM: return GL_MAX;
    default: return GL_INVALID_ENUM;
    }
}

static SDL_bool GLCORE_SupportsBlendMode(SDL_Renderer *renderer, SDL_BlendMode mode)
{
    return GetBlendFunc(SDL_GetBlendModeSrcColorFactor(mode)) != GL_INVALID_ENUM &&
           GetBlendFunc(SDL_GetBlendModeSrcAlphaFactor(mode)) != GL_INVALID_ENUM &&
           GetBlendEquation(SDL_GetBlendModeColorOperation(mode)) != GL_INVALID_ENUM &&
           GetBlendFunc(SDL_GetBlendModeDstColorFactor(mode)) != GL_INVALID_ENUM &&
           GetBlendFunc(SDL_GetBlendModeDstAlphaFactor(mode)) != GL_INVALID_ENUM &&
           GetBlendEquation(SDL_GetBlendModeAlphaOperation(mode)) != GL_INVALID_ENUM;
}

/*** Textures ***/

static void SetScaleMode(GLCORE_RenderData *data, const GLCORE_TextureData *tdata, SDL_ScaleMode mode)
{
    const GLint filter = (mode == SDL_ScaleModeNearest) ? GL_NEAREST : GL_LINEAR;
    int i;
    for (i = 0; i < tdata->planes; ++i) {
        data->glBindTexture(GL_TEXTURE_2D, tdata->tex[i]);
        data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    }
}

static void FreeTexture(GLCORE_RenderData *data, GLCORE_TextureData *tdata)
{
    /* The FBO goes too: a texture attached to a live FBO keeps its memory. */
    if (tdata->fbo) {
        data->glDeleteFramebuffers(1, &tdata->fbo);
    }
    data->glDeleteTextures(tdata->planes, tdata->tex);
    SDL_free(tdata->pixels);
    SDL_free(tdata);
}

static int GLCORE_CreateTexture(SDL_Renderer *renderer, SDL_Texture *texture)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    const SDL_bool target = (texture->access == SDL_TEXTUREACCESS_TARGET);
    GLCORE_TextureData *tdata;
    GLint internal[3] = { GL_RGBA8, GL_R8, GL_R8 };
    SDL_bool swap_rb = SDL_FALSE, opaque = SDL_FALSE;
    int i, rc;

    if (GLCORE_ActivateRenderer(renderer) < 0) {
        return -1;
    }
    tdata = (GLCORE_TextureData *)SDL_calloc(1, sizeof(*tdata));
    if (!tdata) {
        return SDL_OutOfMemory();
    }
    tdata->planes = 1;
    tdata->prog = PROG_TEXTURE;
    tdata->format = GL_RGBA;
    tdata->type = GL_UNSIGNED_BYTE;

    switch (texture->format) {
    case SDL_PIXELFORMAT_ARGB8888:
        swap_rb = SDL_TRUE;
        break;
    case SDL_PIXELFORMAT_ABGR8888:
        break;
    case SDL_PIXELFORMAT_RGB888:
        swap_rb = opaque = SDL_TRUE;
        break;
    case SDL_PIXELFORMAT_BGR888:
        opaque = SDL_TRUE;
        break;
    case SDL_PIXELFORMAT_IYUV:
    case SDL_PIXELFORMAT_YV12:
        tdata->planes = 3;
        tdata->prog = PROG_YUV;
        break;
    case SDL_PIXELFORMAT_NV12:
    case SDL_PIXELFORMAT_NV21:
        tdata->planes = 2;
        tdata->prog = PROG_NV;
        internal[1] = GL_RG8;
        break;
    default:
        SDL_free(tdata);
        return SDL_SetError("Texture format %s not supported", SDL_GetPixelFormatName(texture->format));
    }
    if (tdata->planes > 1) {
        internal[0] = GL_R8;
        tdata->format = GL_RED;
        if (target) {
            SDL_free(tdata);
            return SDL_SetError("YUV textures cannot be render targets");
        }
    } else if (target) {
        /* A target stores real channels, so blending into it works. */
        if (opaque) {
            internal[0] = GL_RGB8;
        }
        if (swap_rb) {
            tdata->format = GL_BGRA;
            tdata->type = GL_UNSIGNED_INT_8_8_8_8_REV;
        }
    }

    if (texture->access == SDL_TEXTUREACCESS_STREAMING) {
        size_t size;
        tdata->pitch = texture->w * SDL_BYTESPERPIXEL(texture->format);
        size = (size_t)texture->h * tdata->pitch;
        if (tdata->planes > 1) {
            size += 2 * (size_t)((texture->h + 1) / 2) * ((tdata->pitch + 1) / 2);
        }
        tdata->pixels = SDL_calloc(1, size);
        if (!tdata->pixels) {
            SDL_free(tdata);
            return SDL_OutOfMemory();
        }
    }

    ClearErrors(data);
    data->glGenTextures(tdata->planes, tdata->tex);
    for (i = 0; i < tdata->planes; ++i) {
        const int w = i ? (texture->w + 1) / 2 : texture->w;
        const int h = i ? (texture->h + 1) / 2 : texture->h;
        data->glBindTexture(GL_TEXTURE_2D, tdata->tex[i]);
        data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        data->glTexImage2D(GL_TEXTURE_2D, 0, internal[i], w, h, 0,
                           internal[i] == GL_RG8 ? GL_RG : tdata->format, tdata->type, NULL);
    }
    /* Other textures keep SDL's byte order and are reordered by the sampler.
       Uploading them as GL_BGRA makes some drivers swizzle on the CPU. */
    if (tdata->planes == 1 && !target) {
        if (swap_rb) {
            data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
            data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
        }
        if (opaque) {
            data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
        }
    } else if (texture->format == SDL_PIXELFORMAT_NV21) { /* UV plane is bound */
        data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_GREEN);
        data->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_G, GL_RED);
    }
    SetScaleMode(data, tdata, texture->scaleMode);
    rc = CheckError(data, "glTexImage2D()");

    if (rc == 0 && target) {
        GLint previous = 0;
        data->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
        data->glGenFramebuffers(1, &tdata->fbo);
        data->glBindFramebuffer(GL_FRAMEBUFFER, tdata->fbo);
        data->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tdata->tex[0], 0);
        if (data->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            rc = SDL_SetError("Render target framebuffer is incomplete");
        }
        data->glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)previous);
    }
    if (rc < 0) {
        FreeTexture(data, tdata);
        return -1;
    }
    texture->driverdata = tdata;
    return 0;
}

static void UploadPlane(GLCORE_RenderData *data, GLuint tex, int x, int y, int w, int h,
                        GLenum format, GLenum type, const void *pixels, int pitch, int bpp)
{
    data->glBindTexture(GL_TEXTURE_2D, tex);
    if (pitch % bpp == 0 && pitch / bpp >= w) {
        data->glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch / bpp);
        data->glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, format, type, pixels);
        data->glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    } else { /* GL cannot express this pitch */
        int row;
        for (row = 0; row < h; ++row) {
            data->glTexSubImage2D(GL_TEXTURE_2D, 0, x, y + row, w, 1, format, type,
                                  (const Uint8 *)pixels + row * pitch);
        }
    }
}

static int BeginUpload(SDL_Renderer *renderer)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    if (GLCORE_ActivateRenderer(renderer) < 0) {
        return -1;
    }
    data->glActiveTexture(GL_TEXTURE0);
    data->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    data->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    return 0;
}

#if SDL_HAVE_YUV
static int GLCORE_UpdateTextureYUV(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *rect,
                                   const Uint8 *Y, int Ypitch, const Uint8 *U, int Upitch,
                                   const Uint8 *V, int Vpitch)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    GLCORE_TextureData *t = (GLCORE_TextureData *)texture->driverdata;
    const int cx = rect->x / 2, cy = rect->y / 2, cw = (rect->w + 1) / 2, ch = (rect->h + 1) / 2;

    if (rect->w <= 0 || rect->h <= 0) {
        return 0;
    }
    if (BeginUpload(renderer) < 0) {
        return -1;
    }
    UploadPlane(data, t->tex[0], rect->x, rect->y, rect->w, rect->h, GL_RED, GL_UNSIGNED_BYTE, Y, Ypitch, 1);
    UploadPlane(data, t->tex[1], cx, cy, cw, ch, GL_RED, GL_UNSIGNED_BYTE, U, Upitch, 1);
    UploadPlane(data, t->tex[2], cx, cy, cw, ch, GL_RED, GL_UNSIGNED_BYTE, V, Vpitch, 1);
    return 0;
}

static int GLCORE_UpdateTextureNV(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *rect,
                                  const Uint8 *Y, int Ypitch, const Uint8 *UV, int UVpitch)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    GLCORE_TextureData *t = (GLCORE_TextureData *)texture->driverdata;

    if (rect->w <= 0 || rect->h <= 0) {
        return 0;
    }
    if (BeginUpload(renderer) < 0) {
        return -1;
    }
    UploadPlane(data, t->tex[0], rect->x, rect->y, rect->w, rect->h, GL_RED, GL_UNSIGNED_BYTE, Y, Ypitch, 1);
    UploadPlane(data, t->tex[1], rect->x / 2, rect->y / 2, (rect->w + 1) / 2, (rect->h + 1) / 2,
                GL_RG, GL_UNSIGNED_BYTE, UV, UVpitch, 2);
    return 0;
}
#endif

static int GLCORE_UpdateTexture(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *rect,
                                const void *pixels, int pitch)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    GLCORE_TextureData *t = (GLCORE_TextureData *)texture->driverdata;

    if (rect->w <= 0 || rect->h <= 0) {
        return 0;
    }
#if SDL_HAVE_YUV
    if (t->planes > 1) { /* planes follow each other in one block */
        const Uint8 *chroma = (const Uint8 *)pixels + rect->h * pitch;
        const int cpitch = (pitch + 1) / 2;
        const Uint8 *second = chroma + ((rect->h + 1) / 2) * cpitch;
        if (t->planes == 2) {
            return GLCORE_UpdateTextureNV(renderer, texture, rect, (const Uint8 *)pixels, pitch, chroma, 2 * cpitch);
        }
        if (texture->format == SDL_PIXELFORMAT_YV12) {
            return GLCORE_UpdateTextureYUV(renderer, texture, rect, (const Uint8 *)pixels, pitch, second, cpitch, chroma, cpitch);
        }
        return GLCORE_UpdateTextureYUV(renderer, texture, rect, (const Uint8 *)pixels, pitch, chroma, cpitch, second, cpitch);
    }
#endif
    if (BeginUpload(renderer) < 0) {
        return -1;
    }
    UploadPlane(data, t->tex[0], rect->x, rect->y, rect->w, rect->h, t->format, t->type, pixels, pitch, 4);
    return 0;
}

static int GLCORE_LockTexture(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *rect,
                              void **pixels, int *pitch)
{
    GLCORE_TextureData *t = (GLCORE_TextureData *)texture->driverdata;
    t->locked = *rect;
    *pixels = (Uint8 *)t->pixels + rect->y * t->pitch + rect->x * SDL_BYTESPERPIXEL(texture->format);
    *pitch = t->pitch;
    return 0;
}

static void GLCORE_UnlockTexture(SDL_Renderer *renderer, SDL_Texture *texture)
{
    GLCORE_TextureData *t = (GLCORE_TextureData *)texture->driverdata;
    SDL_Rect r = t->locked;
    if (t->planes > 1) { /* chroma is not addressable by a sub-rectangle */
        r.x = r.y = 0;
        r.w = texture->w;
        r.h = texture->h;
    }
    GLCORE_UpdateTexture(renderer, texture, &r,
                         (Uint8 *)t->pixels + r.y * t->pitch + r.x * SDL_BYTESPERPIXEL(texture->format), t->pitch);
}

static void GLCORE_SetTextureScaleMode(SDL_Renderer *renderer, SDL_Texture *texture, SDL_ScaleMode mode)
{
    /* The filter belongs to the texture, so draw what was queued with the old one. */
    if (texture->last_command_generation == renderer->render_command_generation) {
        SDL_RenderFlush(renderer);
    }
    if (GLCORE_ActivateRenderer(renderer) == 0) {
        GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
        data->glActiveTexture(GL_TEXTURE0);
        SetScaleMode(data, (GLCORE_TextureData *)texture->driverdata, mode);
    }
}

static int GLCORE_SetRenderTarget(SDL_Renderer *renderer, SDL_Texture *texture)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    if (GLCORE_ActivateRenderer(renderer) < 0) {
        return -1;
    }
    data->glBindFramebuffer(GL_FRAMEBUFFER, texture ? ((GLCORE_TextureData *)texture->driverdata)->fbo
                                                    : data->window_framebuffer);
    return 0;
}

static void GLCORE_DestroyTexture(SDL_Renderer *renderer, SDL_Texture *texture)
{
    GLCORE_TextureData *tdata = (GLCORE_TextureData *)texture->driverdata;
    if (tdata) {
        GLCORE_ActivateRenderer(renderer);
        FreeTexture((GLCORE_RenderData *)renderer->driverdata, tdata);
        texture->driverdata = NULL;
    }
}

static void BindPlanes(GLCORE_RenderData *data, const GLCORE_TextureData *tdata)
{
    int i;
    for (i = tdata->planes - 1; i >= 0; --i) { /* leaves unit 0 active */
        data->glActiveTexture(GL_TEXTURE0 + i);
        data->glBindTexture(GL_TEXTURE_2D, tdata->tex[i]);
    }
}

static int GLCORE_BindTexture(SDL_Renderer *renderer, SDL_Texture *texture, float *texw, float *texh)
{
    if (GLCORE_ActivateRenderer(renderer) < 0) {
        return -1;
    }
    BindPlanes((GLCORE_RenderData *)renderer->driverdata, (GLCORE_TextureData *)texture->driverdata);
    if (texw) {
        *texw = 1.0f;
    }
    if (texh) {
        *texh = 1.0f;
    }
    return 0;
}

static int GLCORE_UnbindTexture(SDL_Renderer *renderer, SDL_Texture *texture)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    int i;
    if (GLCORE_ActivateRenderer(renderer) < 0) {
        return -1;
    }
    for (i = ((GLCORE_TextureData *)texture->driverdata)->planes - 1; i >= 0; --i) {
        data->glActiveTexture(GL_TEXTURE0 + i);
        data->glBindTexture(GL_TEXTURE_2D, 0);
    }
    return 0;
}

/*** Command queue ***/

static int GLCORE_QueueNothing(SDL_Renderer *renderer, SDL_RenderCommand *cmd)
{
    return 0; /* viewport and draw colour travel in the commands and vertices */
}

static SDL_Color CommandColor(const SDL_RenderCommand *cmd)
{
    SDL_Color c;
    c.r = cmd->data.draw.r;
    c.g = cmd->data.draw.g;
    c.b = cmd->data.draw.b;
    c.a = cmd->data.draw.a;
    return c;
}

static int GLCORE_QueueDrawPoints(SDL_Renderer *renderer, SDL_RenderCommand *cmd, const SDL_FPoint *points, int count)
{
    SDL_VertexSolid *v = (SDL_VertexSolid *)SDL_AllocateRenderVertices(renderer, count * sizeof(*v), 0, &cmd->data.draw.first);
    const SDL_Color color = CommandColor(cmd);
    int i;
    if (!v) {
        return -1;
    }
    cmd->data.draw.count = count;
    for (i = 0; i < count; ++i, ++v) {
        v->position.x = 0.5f + points[i].x;
        v->position.y = 0.5f + points[i].y;
        v->color = color;
    }
    return 0;
}

static int GLCORE_QueueDrawLines(SDL_Renderer *renderer, SDL_RenderCommand *cmd, const SDL_FPoint *points, int count)
{
    /* Separate segments. GL draws the pixel a segment starts in and not the one
       it ends in, but an end exactly on a pixel centre is a tie that drivers
       break differently. So pull every end back a quarter pixel, which keeps it
       inside its pixel: each joint is drawn once, by the segment leaving it.
       The last end is pushed out of its pixel instead, so that it is drawn. */
    const int segments = SDL_max(count - 1, 0);
    SDL_VertexSolid *v = (SDL_VertexSolid *)SDL_AllocateRenderVertices(renderer, 2 * segments * sizeof(*v), 0, &cmd->data.draw.first);
    const SDL_Color color = CommandColor(cmd);
    int i;
    if (!v) {
        return -1;
    }
    cmd->data.draw.count = 2 * segments;
    for (i = 0; i < segments; ++i, v += 2) {
        const float angle = SDL_atan2f(points[i + 1].y - points[i].y, points[i + 1].x - points[i].x);
        const float dx = SDL_cosf(angle), dy = SDL_sinf(angle);
        const float end = (i == segments - 1) ? 0.55f : -0.25f;
        v[0].position.x = points[i].x + 0.5f - 0.25f * dx;
        v[0].position.y = points[i].y + 0.5f - 0.25f * dy;
        v[1].position.x = points[i + 1].x + 0.5f + end * dx;
        v[1].position.y = points[i + 1].y + 0.5f + end * dy;
        v[0].color = v[1].color = color;
    }
    return 0;
}

static int GLCORE_QueueGeometry(SDL_Renderer *renderer, SDL_RenderCommand *cmd, SDL_Texture *texture,
                                const float *xy, int xy_stride, const SDL_Color *color, int color_stride,
                                const float *uv, int uv_stride, int num_vertices,
                                const void *indices, int num_indices, int size_indices,
                                float scale_x, float scale_y)
{
    const int count = indices ? num_indices : num_vertices;
    const size_t stride = texture ? sizeof(GLCORE_TexVertex) : sizeof(SDL_VertexSolid);
    Uint8 *out = (Uint8 *)SDL_AllocateRenderVertices(renderer, count * stride, 0, &cmd->data.draw.first);
    int i;
    if (!out) {
        return -1;
    }
    cmd->data.draw.count = count;
    for (i = 0; i < count; ++i, out += stride) {
        SDL_VertexSolid *v = (SDL_VertexSolid *)out; /* common prefix of SDL_Vertex */
        const float *p;
        int j = i;
        if (indices) {
            j = (size_indices == 4)   ? (int)((const Uint32 *)indices)[i]
                : (size_indices == 2) ? ((const Uint16 *)indices)[i]
                                      : ((const Uint8 *)indices)[i];
        }
        p = (const float *)((const char *)xy + j * xy_stride);
        v->position.x = p[0] * scale_x;
        v->position.y = p[1] * scale_y;
        v->color = *(const SDL_Color *)((const char *)color + j * color_stride);
        if (texture) {
            p = (const float *)((const char *)uv + j * uv_stride);
            ((SDL_Vertex *)out)->tex_coord.x = p[0];
            ((SDL_Vertex *)out)->tex_coord.y = p[1];
            ((GLCORE_TexVertex *)out)->unit = 0.0f; /* set by GatherDraw() */
        }
    }
    return 0;
}

/* One GL draw: the commands from start to last, drawn in their order. */
typedef struct
{
    const SDL_RenderCommand *start;
    SDL_RenderCommand *last;
    size_t count;
    SDL_Texture *textures[GLCORE_MAX_UNITS];
    int num_textures;
} GLCORE_Draw;

/* Vertices of consecutive commands are contiguous, so commands that share all
   other state become one draw. With vertices, also writes the texture units. */
static void GatherDraw(const GLCORE_RenderData *data, SDL_RenderCommand *cmd, Uint8 *vertices, GLCORE_Draw *draw)
{
    const SDL_BlendMode blend = cmd->data.draw.blend;
    const SDL_bool multi = cmd->command == SDL_RENDERCMD_GEOMETRY && cmd->data.draw.texture &&
                           ((GLCORE_TextureData *)cmd->data.draw.texture->driverdata)->prog == PROG_TEXTURE;
    const int max_textures = multi ? data->max_units : 1;
    int unit = 0;

    draw->start = draw->last = cmd;
    draw->count = 0;
    draw->num_textures = 1;
    draw->textures[0] = cmd->data.draw.texture;
    for (;;) {
        draw->last = cmd;
        draw->count += cmd->data.draw.count;
        if (vertices && unit > 0) {
            GLCORE_TexVertex *v = (GLCORE_TexVertex *)(vertices + cmd->data.draw.first);
            size_t i;
            for (i = 0; i < cmd->data.draw.count; ++i) {
                v[i].unit = (float)unit;
            }
        }
        do { /* these carry nothing: colours are in the vertices */
            cmd = cmd->next;
        } while (cmd && (cmd->command == SDL_RENDERCMD_NO_OP || cmd->command == SDL_RENDERCMD_SETDRAWCOLOR));
        if (!cmd || cmd->command != draw->start->command || cmd->data.draw.blend != blend) {
            return;
        }
        if (cmd->data.draw.texture != draw->textures[unit]) {
            SDL_Texture *texture = cmd->data.draw.texture;
            if (max_textures == 1 || !texture || ((GLCORE_TextureData *)texture->driverdata)->prog != PROG_TEXTURE) {
                return;
            }
            for (unit = 0; unit < draw->num_textures && draw->textures[unit] != texture; ++unit) {
            }
            if (unit == draw->num_textures) {
                if (unit == max_textures) {
                    return;
                }
                draw->textures[draw->num_textures++] = texture;
            }
        }
    }
}

static int SetDrawState(SDL_Renderer *renderer, const GLCORE_Draw *draw)
{
    const SDL_RenderCommand *cmd = draw->start;
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    SDL_Texture *texture = cmd->data.draw.texture;
    const GLCORE_TextureData *tdata = texture ? (GLCORE_TextureData *)texture->driverdata : NULL;
    const GLCORE_ProgramId program = draw->num_textures > 1 ? PROG_MULTI : tdata ? tdata->prog : PROG_SOLID;
    const SDL_BlendMode blend = cmd->data.draw.blend;
    const SDL_bool target = renderer->target != NULL; /* targets are stored top row first */
    const SDL_Rect *vp = &data->viewport;
    const GLsizei stride = texture ? sizeof(GLCORE_TexVertex) : sizeof(SDL_VertexSolid);
    const size_t first = cmd->data.draw.first;

    if (data->viewport_dirty) {
        data->glViewport(vp->x, target ? vp->y : data->out_h - vp->y - vp->h, vp->w, vp->h);
        data->viewport_dirty = SDL_FALSE;
        data->xform_dirty = SDL_TRUE;
    }
    if (data->cliprect_dirty) {
        /* Always on: ps5-opengl 1.0.4 draws outside the viewport without a
           scissor (its guard band is not limited to the viewport). */
        SDL_Rect c = *vp;
        if (data->cliprect_enabled) {
            const SDL_Rect clip = { vp->x + data->cliprect.x, vp->y + data->cliprect.y, data->cliprect.w, data->cliprect.h };
            if (!SDL_IntersectRect(vp, &clip, &c)) {
                c.w = c.h = 0;
            }
        }
        data->glEnable(GL_SCISSOR_TEST);
        data->glScissor(c.x, target ? c.y : data->out_h - c.y - c.h, c.w, c.h);
        data->cliprect_dirty = SDL_FALSE;
    }

    if (CreateProgram(data, program) < 0) {
        return -1;
    }
    if ((int)program != data->program) {
        data->glUseProgram(data->programs[program].id);
        data->program = program;
        data->xform_dirty = SDL_TRUE;
    }
    if (data->xform_dirty && vp->w > 0 && vp->h > 0) {
        data->glUniform4f(data->programs[program].xform, 2.0f / vp->w, (target ? 2.0f : -2.0f) / vp->h,
                          -1.0f, target ? -1.0f : 1.0f);
        data->xform_dirty = SDL_FALSE;
    }

    if (blend != data->blend) {
        if (blend == SDL_BLENDMODE_NONE) {
            data->glDisable(GL_BLEND);
        } else {
            data->glEnable(GL_BLEND);
            data->glBlendFuncSeparate(GetBlendFunc(SDL_GetBlendModeSrcColorFactor(blend)),
                                      GetBlendFunc(SDL_GetBlendModeDstColorFactor(blend)),
                                      GetBlendFunc(SDL_GetBlendModeSrcAlphaFactor(blend)),
                                      GetBlendFunc(SDL_GetBlendModeDstAlphaFactor(blend)));
            data->glBlendEquationSeparate(GetBlendEquation(SDL_GetBlendModeColorOperation(blend)),
                                          GetBlendEquation(SDL_GetBlendModeAlphaOperation(blend)));
        }
        data->blend = blend;
    }

    if (program == PROG_MULTI) {
        int i;
        for (i = draw->num_textures - 1; i >= 0; --i) { /* leaves unit 0 active */
            data->glActiveTexture(GL_TEXTURE0 + i);
            data->glBindTexture(GL_TEXTURE_2D, ((GLCORE_TextureData *)draw->textures[i]->driverdata)->tex[0]);
        }
        data->texture = texture; /* it is on unit 0 */
    } else if (texture && texture != data->texture) {
        BindPlanes(data, tdata);
        if (tdata->planes > 1) {
            const int mode = (int)SDL_GetYUVConversionModeForResolution(texture->w, texture->h);
            if (mode < 0 || mode >= (int)SDL_arraysize(YUV_CONSTANTS)) {
                return SDL_SetError("Unsupported YUV conversion mode: %d", mode);
            }
            data->glUniform3fv(data->programs[program].yuv_offset, 1, YUV_CONSTANTS[mode].offset);
            data->glUniformMatrix3fv(data->programs[program].yuv_matrix, 1, GL_FALSE, YUV_CONSTANTS[mode].matrix);
        }
        data->texture = texture;
    }

    if ((texture != NULL) != data->texcoords) {
        data->texcoords = (texture != NULL);
        if (texture) {
            data->glEnableVertexAttribArray(2);
        } else {
            data->glDisableVertexAttribArray(2);
        }
    }
    if ((program == PROG_MULTI) != data->units) {
        data->units = (program == PROG_MULTI);
        if (data->units) {
            data->glEnableVertexAttribArray(3);
        } else {
            data->glDisableVertexAttribArray(3);
        }
    }
    if (data->units) {
        data->glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, (const void *)(first + offsetof(GLCORE_TexVertex, unit)));
    }
    data->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (const void *)(first + offsetof(SDL_VertexSolid, position)));
    data->glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, (const void *)(first + offsetof(SDL_VertexSolid, color)));
    if (texture) {
        data->glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (const void *)(first + offsetof(SDL_Vertex, tex_coord)));
    }
    return 0;
}

static void UploadVertices(GLCORE_RenderData *data, const void *vertices, size_t size)
{
    const int i = data->vbo_index;
    data->vbo_index = (i + 1) % (int)SDL_arraysize(data->vbo);
    data->glBindBuffer(GL_ARRAY_BUFFER, data->vbo[i]);
    if (size > data->vbo_size[i]) {
        size_t capacity = 65536;
        while (capacity < size) {
            capacity *= 2;
        }
        data->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)capacity, NULL, GL_STREAM_DRAW);
        data->vbo_size[i] = capacity;
    }
    if (size) {
        data->glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)size, vertices);
    }
}

static int GLCORE_RunCommandQueue(SDL_Renderer *renderer, SDL_RenderCommand *cmd, void *vertices, size_t vertsize)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    GLCORE_Draw draw;
    int w, rc = 0;

    if (GLCORE_ActivateRenderer(renderer) < 0) {
        return -1;
    }
    GLCORE_GetOutputSize(renderer, &w, &data->out_h);
    data->glBindVertexArray(data->vao);
    if (data->max_units > 1) {
        SDL_RenderCommand *c = cmd;
        while (c) {
            if (c->command == SDL_RENDERCMD_GEOMETRY) {
                GatherDraw(data, c, (Uint8 *)vertices, &draw);
                c = draw.last;
            }
            c = c->next;
        }
    }
    UploadVertices(data, vertices, vertsize);
    data->viewport_dirty = data->cliprect_dirty = data->xform_dirty = SDL_TRUE;
    data->texture = NULL;
    data->blend = SDL_BLENDMODE_INVALID;
    data->program = -1;

    for (; cmd; cmd = cmd->next) {
        switch (cmd->command) {
        case SDL_RENDERCMD_SETVIEWPORT:
            data->viewport = cmd->data.viewport.rect;
            data->viewport_dirty = data->cliprect_dirty = SDL_TRUE;
            break;

        case SDL_RENDERCMD_SETCLIPRECT:
            data->cliprect_enabled = cmd->data.cliprect.enabled;
            data->cliprect = cmd->data.cliprect.rect;
            data->cliprect_dirty = SDL_TRUE;
            break;

        case SDL_RENDERCMD_CLEAR:
            /* SDL clears the whole target, whatever the clip rectangle is. */
            data->glDisable(GL_SCISSOR_TEST);
            data->cliprect_dirty = SDL_TRUE;
            data->glClearColor(cmd->data.color.r / 255.0f, cmd->data.color.g / 255.0f,
                               cmd->data.color.b / 255.0f, cmd->data.color.a / 255.0f);
            data->glClear(GL_COLOR_BUFFER_BIT);
            break;

        case SDL_RENDERCMD_DRAW_POINTS:
        case SDL_RENDERCMD_DRAW_LINES:
        case SDL_RENDERCMD_GEOMETRY:
        {
            const GLenum mode = cmd->command == SDL_RENDERCMD_DRAW_POINTS ? GL_POINTS
                              : cmd->command == SDL_RENDERCMD_DRAW_LINES  ? GL_LINES
                                                                          : GL_TRIANGLES;
            GatherDraw(data, cmd, NULL, &draw);
            cmd = draw.last;
            if (SetDrawState(renderer, &draw) < 0) {
                rc = -1;
            } else {
                data->glDrawArrays(mode, 0, (GLsizei)draw.count);
            }
            break;
        }

        default: /* SETDRAWCOLOR, NO_OP, and commands this driver never queues */
            break;
        }
    }
    return rc;
}

static int GLCORE_RenderReadPixels(SDL_Renderer *renderer, const SDL_Rect *rect,
                                   Uint32 pixel_format, void *pixels, int pitch)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    const int length = rect->w * 4;
    Uint8 *temp;
    int w, h, rc;

    if (rect->w <= 0 || rect->h <= 0) {
        return 0;
    }
    if (GLCORE_ActivateRenderer(renderer) < 0) {
        return -1;
    }
    temp = (Uint8 *)SDL_malloc((size_t)rect->h * length + length); /* one spare row for flipping */
    if (!temp) {
        return SDL_OutOfMemory();
    }
    SDL_GetRendererOutputSize(renderer, &w, &h);
    ClearErrors(data);
    data->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    data->glPixelStorei(GL_PACK_ALIGNMENT, 1);
    data->glReadPixels(rect->x, renderer->target ? rect->y : h - rect->y - rect->h, rect->w, rect->h,
                       GL_RGBA, GL_UNSIGNED_BYTE, temp);
    rc = CheckError(data, "glReadPixels()");
    if (rc == 0) {
        if (!renderer->target) { /* the window is stored bottom row first */
            Uint8 *top = temp, *bottom = temp + (size_t)(rect->h - 1) * length, *spare = temp + (size_t)rect->h * length;
            for (; top < bottom; top += length, bottom -= length) {
                SDL_memcpy(spare, top, length);
                SDL_memcpy(top, bottom, length);
                SDL_memcpy(bottom, spare, length);
            }
        }
        rc = SDL_ConvertPixels(rect->w, rect->h, SDL_PIXELFORMAT_ABGR8888, temp, length, pixel_format, pixels, pitch);
    }
    SDL_free(temp);
    return rc;
}

static int GLCORE_RenderPresent(SDL_Renderer *renderer)
{
    if (GLCORE_ActivateRenderer(renderer) < 0) {
        return -1;
    }
    return SDL_GL_SwapWindowWithResult(renderer->window);
}

static int GLCORE_SetVSync(SDL_Renderer *renderer, const int vsync)
{
    if (GLCORE_ActivateRenderer(renderer) < 0 || SDL_GL_SetSwapInterval(vsync ? 1 : 0) < 0) {
        return -1;
    }
    if (SDL_GL_GetSwapInterval() != 0) {
        renderer->info.flags |= SDL_RENDERER_PRESENTVSYNC;
    } else {
        renderer->info.flags &= ~SDL_RENDERER_PRESENTVSYNC;
    }
    return 0;
}

static void GLCORE_DestroyRenderer(SDL_Renderer *renderer)
{
    GLCORE_RenderData *data = (GLCORE_RenderData *)renderer->driverdata;
    int i;
    if (data) {
        if (data->context) {
            if (data->glDeleteVertexArrays && GLCORE_ActivateRenderer(renderer) == 0) {
                for (i = 0; i < PROG_COUNT; ++i) {
                    data->glDeleteProgram(data->programs[i].id); /* 0 is ignored */
                }
                data->glDeleteBuffers(SDL_arraysize(data->vbo), data->vbo);
                data->glDeleteVertexArrays(1, &data->vao);
            }
            SDL_GL_DeleteContext(data->context);
        }
        SDL_free(data);
    }
    SDL_free(renderer);
}

static SDL_Renderer *GLCORE_CreateRenderer(SDL_Window *window, Uint32 flags)
{
    SDL_Renderer *renderer = NULL;
    GLCORE_RenderData *data;
    const Uint32 window_flags = SDL_GetWindowFlags(window);
    int profile = 0, major = 0, minor = 0;
    SDL_bool recreated = SDL_FALSE;
    GLint value = 0;

    if (SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, &profile) < 0 ||
        SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &major) < 0 ||
        SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &minor) < 0) {
        return NULL;
    }
    /* A newer Core version the application asked for is kept. */
    if (profile != SDL_GL_CONTEXT_PROFILE_CORE || major * 10 + minor < 33) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    }
    if (!(window_flags & SDL_WINDOW_OPENGL) || profile == SDL_GL_CONTEXT_PROFILE_ES) {
        recreated = SDL_TRUE;
        if (SDL_RecreateWindow(window, (window_flags & ~(SDL_WINDOW_VULKAN | SDL_WINDOW_METAL)) | SDL_WINDOW_OPENGL) < 0) {
            goto error;
        }
    }

    renderer = (SDL_Renderer *)SDL_calloc(1, sizeof(*renderer));
    data = (GLCORE_RenderData *)SDL_calloc(1, sizeof(*data));
    if (!renderer || !data) {
        SDL_free(data);
        SDL_OutOfMemory();
        goto error;
    }
    renderer->info = GLCORE_RenderDriver.info;
    renderer->info.flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE;
    renderer->driverdata = data;
    renderer->window = window;

    data->context = SDL_GL_CreateContext(window);
    if (!data->context || SDL_GL_MakeCurrent(window, data->context) < 0 || LoadFunctions(data) < 0) {
        goto error;
    }
    ClearErrors(data);
    data->glGenVertexArrays(1, &data->vao);
    data->glBindVertexArray(data->vao);
    data->glGenBuffers(SDL_arraysize(data->vbo), data->vbo);
    data->glEnableVertexAttribArray(0);
    data->glEnableVertexAttribArray(1);
    /* Built now, so that a broken shader compiler fails here, not mid-frame. */
    if (CreateProgram(data, PROG_SOLID) < 0 || CreateProgram(data, PROG_TEXTURE) < 0) {
        goto error;
    }
    {
        const char *hint = SDL_GetHint(GLCORE_HINT_BATCH_TEXTURES);
        data->max_units = hint ? SDL_atoi(hint) : GLCORE_MAX_UNITS;
        data->max_units = SDL_clamp(data->max_units, 1, GLCORE_MAX_UNITS);
    }
    if (data->max_units > 1 && CreateProgram(data, PROG_MULTI) < 0) {
        goto error;
    }
    data->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &value);
    data->window_framebuffer = (GLuint)value;
    value = 0;
    data->glGetIntegerv(GL_MAX_TEXTURE_SIZE, &value);
    renderer->info.max_texture_width = renderer->info.max_texture_height = value;
    if (CheckError(data, "Renderer setup") < 0) {
        goto error;
    }

    SDL_GL_SetSwapInterval((flags & SDL_RENDERER_PRESENTVSYNC) ? 1 : 0);
    if (SDL_GL_GetSwapInterval() != 0) {
        renderer->info.flags |= SDL_RENDERER_PRESENTVSYNC;
    }

    renderer->GetOutputSize = GLCORE_GetOutputSize;
    renderer->SupportsBlendMode = GLCORE_SupportsBlendMode;
    renderer->CreateTexture = GLCORE_CreateTexture;
    renderer->UpdateTexture = GLCORE_UpdateTexture;
#if SDL_HAVE_YUV
    renderer->UpdateTextureYUV = GLCORE_UpdateTextureYUV;
    renderer->UpdateTextureNV = GLCORE_UpdateTextureNV;
    renderer->info.texture_formats[renderer->info.num_texture_formats++] = SDL_PIXELFORMAT_YV12;
    renderer->info.texture_formats[renderer->info.num_texture_formats++] = SDL_PIXELFORMAT_IYUV;
    renderer->info.texture_formats[renderer->info.num_texture_formats++] = SDL_PIXELFORMAT_NV12;
    renderer->info.texture_formats[renderer->info.num_texture_formats++] = SDL_PIXELFORMAT_NV21;
#endif
    renderer->LockTexture = GLCORE_LockTexture;
    renderer->UnlockTexture = GLCORE_UnlockTexture;
    renderer->SetTextureScaleMode = GLCORE_SetTextureScaleMode;
    renderer->SetRenderTarget = GLCORE_SetRenderTarget;
    renderer->QueueSetViewport = GLCORE_QueueNothing;
    renderer->QueueSetDrawColor = GLCORE_QueueNothing;
    renderer->QueueDrawPoints = GLCORE_QueueDrawPoints;
    renderer->QueueDrawLines = GLCORE_QueueDrawLines;
    renderer->QueueGeometry = GLCORE_QueueGeometry;
    renderer->RunCommandQueue = GLCORE_RunCommandQueue;
    renderer->RenderReadPixels = GLCORE_RenderReadPixels;
    renderer->RenderPresent = GLCORE_RenderPresent;
    renderer->DestroyTexture = GLCORE_DestroyTexture;
    renderer->DestroyRenderer = GLCORE_DestroyRenderer;
    renderer->SetVSync = GLCORE_SetVSync;
    renderer->GL_BindTexture = GLCORE_BindTexture;
    renderer->GL_UnbindTexture = GLCORE_UnbindTexture;
    renderer->rect_index_order[0] = 0;
    renderer->rect_index_order[1] = 1;
    renderer->rect_index_order[2] = 3;
    renderer->rect_index_order[3] = 1;
    renderer->rect_index_order[4] = 3;
    renderer->rect_index_order[5] = 2;
    return renderer;

error:
    if (renderer) {
        GLCORE_DestroyRenderer(renderer);
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, profile);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
    if (recreated) {
        SDL_RecreateWindow(window, window_flags);
    }
    return NULL;
}

SDL_RenderDriver GLCORE_RenderDriver = {
    GLCORE_CreateRenderer,
    { "openglcore",
      (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE),
      4,
      { SDL_PIXELFORMAT_ARGB8888,
        SDL_PIXELFORMAT_ABGR8888,
        SDL_PIXELFORMAT_RGB888,
        SDL_PIXELFORMAT_BGR888 },
      0,
      0 }
};

#endif /* SDL_VIDEO_RENDER_OGL_CORE && !SDL_RENDER_DISABLED */

/* vi: set ts=4 sw=4 expandtab: */
