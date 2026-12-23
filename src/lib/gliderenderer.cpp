#include <lib/gliderenderer.h>
#include <lib/winapp.h>
#include <lib/renderer.h>
#include <lib/glidetmu.h>
#include <lib/memmap.h>
#include <lib/window.h>
#include <string>
#include <SDL3/SDL.h>
#include <cstring>
#include <SDL3/SDL_opengl.h>

namespace win32
{

static PFNGLBLENDFUNCSEPARATEPROC glBlendFuncSeparate;
static PFNGLATTACHSHADERPROC glAttachShader;
static PFNGLCOMPILESHADERPROC glCompileShader;
static PFNGLCREATEPROGRAMPROC glCreateProgram;
static PFNGLCREATESHADERPROC glCreateShader;
static PFNGLGETSHADERIVPROC glGetShaderiv;
static PFNGLGETPROGRAMIVPROC glGetProgramiv;
static PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog;
static PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog;
static PFNGLLINKPROGRAMPROC glLinkProgram;
static PFNGLSHADERSOURCEPROC glShaderSource;
static PFNGLUSEPROGRAMPROC glUseProgram;
static PFNGLGETATTRIBLOCATIONPROC glGetAttribLocation;
static PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer;
static PFNGLGENVERTEXARRAYSPROC glGenVertexArrays;
static PFNGLBINDVERTEXARRAYPROC glBindVertexArray;
static PFNGLBUFFERDATAPROC glBufferData;
static PFNGLGENBUFFERSPROC glGenBuffers;
static PFNGLBINDBUFFERPROC glBindBuffer;
static PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray;
static PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation;
static PFNGLUNIFORMMATRIX4FVPROC glUniformMatrix4fv;
static PFNGLUNIFORM1IPROC glUniform1i;
static PFNGLUNIFORM3FPROC glUniform3f;
static PFNGLUNIFORM4FPROC glUniform4f;
static PFNGLACTIVETEXTUREPROC glActiveTexture;
static PFNGLTEXSTORAGE2DPROC glTexStorage2D;
static PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers;
static PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers;
static PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer;
static PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D;
static PFNGLFRAMEBUFFERRENDERBUFFERPROC glFramebufferRenderbuffer;
static PFNGLGENRENDERBUFFERSPROC glGenRenderbuffers;
static PFNGLDELETERENDERBUFFERSPROC glDeleteRenderbuffers;
static PFNGLBINDRENDERBUFFERPROC glBindRenderbuffer;
static PFNGLRENDERBUFFERSTORAGEPROC glRenderbufferStorage;
static PFNGLDRAWBUFFERSPROC glDrawBuffers;

static const char g_glVertexShader[] = ""
"#version 400\n"
"in vec3 g_position;"
"in vec4 g_color;"
"in vec2 g_texCoord;"
"in vec4 g_combine;"
"in vec4 g_atlasInfo;"
"in float g_fog;"
"out float v_fog;"
"out vec3 v_texCoord;"
"out vec4 v_color;"
"flat out vec4 v_combine;"
"flat out vec4 v_atlasInfo;"
"uniform mat4 u_transform;"
"void main()"
"{"
"    v_texCoord = vec3(g_texCoord.st, g_combine.q);"
"    v_combine = g_combine;"
"    v_color = g_color;"
"    v_atlasInfo = g_atlasInfo;"
"    v_fog = g_fog;"
"    gl_Position = u_transform * vec4(g_position, 1.0);"
"}";

static const char g_glFragmentShader[] =
"#version 400\n"
"in vec3 v_texCoord;"
"in vec4 v_color;"
"flat in vec4 v_combine;"
"flat in vec4 v_atlasInfo;"
"in float v_fog;"
"layout (location=0) out vec4 o_color;"
"uniform sampler2D u_texture;"
"uniform vec4 u_chromakey;"
"uniform vec3 u_fogColor;"
""
"vec4 getColor(vec2 coords)"
"{"
"    vec2 texCoords = (v_atlasInfo.pq + clamp(coords, 0, v_atlasInfo.t-1))/v_atlasInfo.s;"
"    return texture2D(u_texture, texCoords);"
"}"
"void main()"
"{"
"    vec2 texelPos = (v_texCoord.st/v_texCoord.p)*v_atlasInfo.t/(256.0);"
"    vec2 tex1mod = mod(vec2(texelPos.x-0.25, texelPos.y-0.25), v_atlasInfo.t);"
"    vec2 tex2mod = mod(vec2(texelPos.x+0.25, texelPos.y-0.25), v_atlasInfo.t);"
"    vec2 tex3mod = mod(vec2(texelPos.x-0.25, texelPos.y+0.25), v_atlasInfo.t);"
"    vec2 tex4mod = mod(vec2(texelPos.x+0.25, texelPos.y+0.25), v_atlasInfo.t);"
"    vec2 tex1clamp = clamp(vec2(texelPos.x-0.25, texelPos.y-0.25), 0, v_atlasInfo.t);"
"    vec2 tex2clamp = clamp(vec2(texelPos.x+0.25, texelPos.y-0.25), 0, v_atlasInfo.t);"
"    vec2 tex3clamp = clamp(vec2(texelPos.x-0.25, texelPos.y+0.25), 0, v_atlasInfo.t);"
"    vec2 tex4clamp = clamp(vec2(texelPos.x+0.25, texelPos.y+0.25), 0, v_atlasInfo.t);"
"    vec2 tex1 = mix(tex1clamp, tex1mod, v_combine.p);"
"    vec2 tex2 = mix(tex2clamp, tex2mod, v_combine.p);"
"    vec2 tex3 = mix(tex3clamp, tex3mod, v_combine.p);"
"    vec2 tex4 = mix(tex4clamp, tex4mod, v_combine.p);"
"    vec4 c1 = mix(getColor(tex1), getColor(tex2), 0.5);"
"    vec4 c2 = mix(getColor(tex3), getColor(tex4), 0.5);"
"    vec4 textureColor = mix(c1, c2, 0.5);"
"    vec4 color = vec4(mix(v_color.rgb, v_color.rgb * textureColor.rgb, v_combine.s),"
"                      mix(v_color.a, v_color.a * textureColor.a, v_combine.t));"
"    if (color.a < 0.0625) discard;"
"    if (u_chromakey.a > 0.5 && all(lessThan(abs(color.rgb - u_chromakey.rgb), vec3(0.02)))) discard;"
"    color.rgb = mix(color.rgb, u_fogColor, v_fog);"
"    o_color = color;"
"}";

struct GlVertex
{
    float       x, y, z;
    x86::reg32  color;
    float       u, v;
    float       colorCombine, alphaCombine, texWrap, u2;
    float       atlasSize, width, offX, offY;
    float       fog;
};

static const x86::reg32 s_maxVertexCount = 32000;
/* 4096: the NFS II SE menus use more different 256x256 textures than a 2048 atlas holds (64), so they were
   evicted and uploaded again every frame */
static const x86::reg32 s_atlasSize = 4096;

GlideRenderer::GlideRenderer(Renderer* renderer)
    :   m_renderer(renderer)
    ,   m_vertices(new GlVertex[s_maxVertexCount])
    ,   m_vertexCount(0)
    ,   m_zBuffer(true)
    ,   m_zTest(true)
    ,   m_alphaBlend(true)
    ,   m_clip(false)
    ,   m_chromakey(false)
    ,   m_chromakeyColor(0)
    ,   m_wBuffer(false)
    ,   m_fog(false)
    ,   m_fogColor(0)
{
    m_clipRect[0] = m_clipRect[1] = m_clipRect[2] = m_clipRect[3] = 0;
    for (int i = 0; i < 64; ++i)
        m_fogTable[i] = 0;
    m_tmus[0] = new GlideTMU(s_atlasSize);
    //m_tmus[1] = new GlideTMU(s_atlasSize);
    m_renderer->setCurrent();
    glBlendFuncSeparate = (PFNGLBLENDFUNCSEPARATEPROC)SDL_GL_GetProcAddress("glBlendFuncSeparate");
    NFS2_ASSERT(glBlendFuncSeparate);
    glAttachShader = (PFNGLATTACHSHADERPROC)SDL_GL_GetProcAddress("glAttachShader");
    NFS2_ASSERT(glAttachShader);
    glCompileShader = (PFNGLCOMPILESHADERPROC)SDL_GL_GetProcAddress("glCompileShader");
    NFS2_ASSERT(glCompileShader);
    glCreateProgram = (PFNGLCREATEPROGRAMPROC)SDL_GL_GetProcAddress("glCreateProgram");
    NFS2_ASSERT(glCreateProgram);
    glCreateShader = (PFNGLCREATESHADERPROC)SDL_GL_GetProcAddress("glCreateShader");
    NFS2_ASSERT(glCreateShader);
    glGetProgramiv = (PFNGLGETPROGRAMIVPROC)SDL_GL_GetProcAddress("glGetProgramiv");
    NFS2_ASSERT(glGetProgramiv);
    glGetShaderiv = (PFNGLGETSHADERIVPROC)SDL_GL_GetProcAddress("glGetShaderiv");
    NFS2_ASSERT(glGetShaderiv);
    glGetProgramInfoLog = (PFNGLGETPROGRAMINFOLOGPROC)SDL_GL_GetProcAddress("glGetProgramInfoLog");
    NFS2_ASSERT(glGetProgramInfoLog);
    glGetShaderInfoLog = (PFNGLGETSHADERINFOLOGPROC)SDL_GL_GetProcAddress("glGetShaderInfoLog");
    NFS2_ASSERT(glGetShaderInfoLog);
    glLinkProgram = (PFNGLLINKPROGRAMPROC)SDL_GL_GetProcAddress("glLinkProgram");
    NFS2_ASSERT(glLinkProgram);
    glShaderSource = (PFNGLSHADERSOURCEPROC)SDL_GL_GetProcAddress("glShaderSource");
    NFS2_ASSERT(glShaderSource);
    glUseProgram = (PFNGLUSEPROGRAMPROC)SDL_GL_GetProcAddress("glUseProgram");
    NFS2_ASSERT(glUseProgram);
    glGetAttribLocation = (PFNGLGETATTRIBLOCATIONPROC)SDL_GL_GetProcAddress("glGetAttribLocation");
    NFS2_ASSERT(glGetAttribLocation);
    glVertexAttribPointer = (PFNGLVERTEXATTRIBPOINTERPROC)SDL_GL_GetProcAddress("glVertexAttribPointer");
    NFS2_ASSERT(glVertexAttribPointer);
    glGenVertexArrays = (PFNGLGENVERTEXARRAYSPROC)SDL_GL_GetProcAddress("glGenVertexArrays");
    NFS2_ASSERT(glGenVertexArrays);
    glBindVertexArray = (PFNGLBINDVERTEXARRAYPROC)SDL_GL_GetProcAddress("glBindVertexArray");
    NFS2_ASSERT(glBindVertexArray);
    glGenBuffers = (PFNGLGENBUFFERSPROC)SDL_GL_GetProcAddress("glGenBuffers");
    NFS2_ASSERT(glGenBuffers);
    glBindBuffer = (PFNGLBINDBUFFERPROC)SDL_GL_GetProcAddress("glBindBuffer");
    NFS2_ASSERT(glBindBuffer);
    glBufferData = (PFNGLBUFFERDATAPROC)SDL_GL_GetProcAddress("glBufferData");
    NFS2_ASSERT(glBufferData);
    glEnableVertexAttribArray = (PFNGLENABLEVERTEXATTRIBARRAYPROC)SDL_GL_GetProcAddress("glEnableVertexAttribArray");
    NFS2_ASSERT(glEnableVertexAttribArray);
    glGetUniformLocation = (PFNGLGETUNIFORMLOCATIONPROC)SDL_GL_GetProcAddress("glGetUniformLocation");
    NFS2_ASSERT(glGetUniformLocation);
    glUniformMatrix4fv = (PFNGLUNIFORMMATRIX4FVPROC)SDL_GL_GetProcAddress("glUniformMatrix4fv");
    NFS2_ASSERT(glUniformMatrix4fv);
    glUniform1i = (PFNGLUNIFORM1IPROC)SDL_GL_GetProcAddress("glUniform1i");
    NFS2_ASSERT(glUniform1i);
    glUniform3f = (PFNGLUNIFORM3FPROC)SDL_GL_GetProcAddress("glUniform3f");
    NFS2_ASSERT(glUniform3f);
    glUniform4f = (PFNGLUNIFORM4FPROC)SDL_GL_GetProcAddress("glUniform4f");
    NFS2_ASSERT(glUniform4f);
    glActiveTexture = (PFNGLACTIVETEXTUREPROC)SDL_GL_GetProcAddress("glActiveTexture");
    NFS2_ASSERT(glActiveTexture);
    glTexStorage2D = (PFNGLTEXSTORAGE2DPROC)SDL_GL_GetProcAddress("glTexStorage2D");
    NFS2_ASSERT(glTexStorage2D);
    glGenFramebuffers = (PFNGLGENFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glGenFramebuffers");
    NFS2_ASSERT(glGenFramebuffers);
    glDeleteFramebuffers = (PFNGLDELETEFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glDeleteFramebuffers");
    NFS2_ASSERT(glDeleteFramebuffers);
    glBindFramebuffer = (PFNGLBINDFRAMEBUFFERPROC)SDL_GL_GetProcAddress("glBindFramebuffer");
    NFS2_ASSERT(glBindFramebuffer);
    glFramebufferTexture2D = (PFNGLFRAMEBUFFERTEXTURE2DPROC)SDL_GL_GetProcAddress("glFramebufferTexture2D");
    NFS2_ASSERT(glFramebufferTexture2D);
    glFramebufferRenderbuffer = (PFNGLFRAMEBUFFERRENDERBUFFERPROC)SDL_GL_GetProcAddress("glFramebufferRenderbuffer");
    NFS2_ASSERT(glFramebufferRenderbuffer);
    glGenRenderbuffers = (PFNGLGENRENDERBUFFERSPROC)SDL_GL_GetProcAddress("glGenRenderbuffers");
    NFS2_ASSERT(glGenRenderbuffers);
    glDeleteRenderbuffers = (PFNGLDELETERENDERBUFFERSPROC)SDL_GL_GetProcAddress("glDeleteRenderbuffers");
    NFS2_ASSERT(glDeleteRenderbuffers);
    glBindRenderbuffer = (PFNGLBINDRENDERBUFFERPROC)SDL_GL_GetProcAddress("glBindRenderbuffer");
    NFS2_ASSERT(glBindRenderbuffer);
    glRenderbufferStorage = (PFNGLRENDERBUFFERSTORAGEPROC)SDL_GL_GetProcAddress("glRenderbufferStorage");
    NFS2_ASSERT(glRenderbufferStorage);
    glDrawBuffers = (PFNGLDRAWBUFFERSPROC)SDL_GL_GetProcAddress("glDrawBuffers");
    NFS2_ASSERT(glDrawBuffers);

    compileShaders();
    glGenTextures(1, &m_atlas);
    glBindTexture(GL_TEXTURE_2D, m_atlas);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, s_atlasSize, s_atlasSize);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);

    glGenVertexArrays(1, &m_vertexArray);
    glBindVertexArray(m_vertexArray);
    glGenBuffers(1, &m_vertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_vertexBuffer);

    glGenRenderbuffers(1, &m_depthBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depthBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, m_renderer->m_width, m_renderer->m_height);

    glGenFramebuffers(1, &m_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_renderer->m_texture, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depthBuffer);
    GLenum drawBuffers[1] = { GL_COLOR_ATTACHMENT0 };
    glDrawBuffers(1, drawBuffers);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    m_renderer->clearCurrent();
}

GlideRenderer::~GlideRenderer()
{
    delete[] m_vertices;
    delete m_tmus[0];
    glDeleteFramebuffers(1, &m_framebuffer);
}

void GlideRenderer::compileShaders()
{
    GLuint vertexShader, fragmentShader;
    const GLint vertexShaderLen = sizeof(g_glVertexShader) - 1;
    const GLint fragmentShaderLen = sizeof(g_glFragmentShader) - 1;
    const GLchar* vertexShaderSrc = g_glVertexShader;
    const GLchar* fragmentShaderSrc = g_glFragmentShader;
    GLint status = 0;

    vertexShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertexShader, 1, &vertexShaderSrc, &vertexShaderLen);
    glCompileShader(vertexShader);

    glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &status);
    if (!status)
    {
        GLint maxLen = 0;
        GLsizei len = 0;
        glGetShaderiv(vertexShader, GL_INFO_LOG_LENGTH, &maxLen);
        if (maxLen > 1)
        {
            GLchar *log = (GLchar *)malloc(maxLen);
            glGetShaderInfoLog(vertexShader, maxLen, &len, log);
            SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%s", log);
            free(log);
        }
    }
    fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragmentShader, 1, &fragmentShaderSrc, &fragmentShaderLen);
    glCompileShader(fragmentShader);

    glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &status);
    if (!status)
    {
        GLint maxLen = 0;
        GLsizei len = 0;
        glGetShaderiv(fragmentShader, GL_INFO_LOG_LENGTH, &maxLen);
        if (maxLen > 1)
        {
            GLchar *log = (GLchar *)malloc(maxLen);
            glGetShaderInfoLog(fragmentShader, maxLen, &len, log);
            SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%s", log);
            free(log);
        }
    }

    m_shaderProgram = glCreateProgram();
    glAttachShader(m_shaderProgram, vertexShader);
    glAttachShader(m_shaderProgram, fragmentShader);
    glLinkProgram(m_shaderProgram);

    glGetProgramiv(m_shaderProgram, GL_LINK_STATUS, &status);
    if (!status)
    {
        GLint maxLen = 0;
        GLsizei len = 0;
        glGetProgramiv(m_shaderProgram, GL_INFO_LOG_LENGTH, &maxLen);
        if (maxLen > 1)
        {
            GLchar *log = (GLchar *)malloc(maxLen);
            glGetProgramInfoLog(m_shaderProgram, maxLen, &len, log);
            SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%s", log);
            free(log);
        }
    }
    m_attributes[0] = glGetAttribLocation(m_shaderProgram, "g_position");
    m_attributes[1] = glGetAttribLocation(m_shaderProgram, "g_color");
    m_attributes[2] = glGetAttribLocation(m_shaderProgram, "g_texCoord");
    m_attributes[3] = glGetAttribLocation(m_shaderProgram, "g_combine");
    m_attributes[4] = glGetAttribLocation(m_shaderProgram, "g_atlasInfo");
    m_attributes[5] = glGetAttribLocation(m_shaderProgram, "g_fog");
    m_transform = glGetUniformLocation(m_shaderProgram, "u_transform");
    m_chromakeyUniform = glGetUniformLocation(m_shaderProgram, "u_chromakey");
    m_fogColorUniform = glGetUniformLocation(m_shaderProgram, "u_fogColor");
    //glUniform1i(glGetUniformLocation(m_shaderProgram, "u_texture"), 0);
}

void GlideRenderer::clear(x86::reg32 color)
{
    m_renderer->setCurrent();
    glDepthMask(true);
    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_renderer->m_texture, 0);
    glClearColor(float(color >> 16 & 0xff)/255.0f, float(color >> 8 & 0xff)/255.0f, float(color >> 0 & 0xff)/255.0f, 0.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_renderer->clearCurrent();
}

void GlideRenderer::render(x86::reg32 buffer)
{
    m_renderer->m_currentBuffer = buffer;
}

void GlideRenderer::flush()
{
    DrawCall dcall;
    dcall.zTest = m_zTest;
    dcall.zBuffer = m_zBuffer;
    dcall.alphaBlend = m_alphaBlend;
    dcall.clip = m_clip;
    for (int i = 0; i < 4; ++i)
        dcall.clipRect[i] = m_clipRect[i];
    dcall.chromakey = m_chromakey;
    dcall.chromakeyColor = m_chromakeyColor;
    dcall.fogColor = m_fogColor;
    dcall.lastTriangle = m_vertexCount;
    m_drawCalls.push_back(dcall);
}

/* measurement: one line every 5 seconds about the Glide frames (frame rate, work per frame) */
namespace
{
    struct GlidePerf
    {
        Uint64 windowStart, lastSwap, swapNs, uploadNs, maxGapNs;
        unsigned frames, triangles, drawCalls, uploads, skippedUploads;
        unsigned evictions, uploadsBySize[4];     /* uploads of 256, 128, 64 and smaller textures */
        Uint64 hashNs;
        unsigned frameTimes[4];                   /* frames up to 20 ms, up to 36 ms, up to 60 ms, longer */
        unsigned agedOut, slowFramesLogged;
        Uint64 lastSwapNs;                        /* how long the previous swap took */
        unsigned frameDownloads, frameUploads, frameEvictions;
    };
    GlidePerf s_glidePerf = {};
}

namespace
{
    /* measurement: NFS II SE keeps its settings (the layout of config.dat) at this address while it runs. Log what
       changes in them, to see what the controls menu writes, e.g. for "Standard". */
    const x86::reg32 s_configAddress = 0x7359b0;
    const x86::reg32 s_configSize = 0x2ac;
    x86::reg8 s_configCopy[0x2ac];
    bool s_configKnown = false;

    void watchConfig(WinApplication* app, uint64_t frame)
    {
        if (g_isNFS3 || !app || frame % 15 != 0 || !MemMap::findBlock(s_configAddress)
            || !MemMap::findBlock(s_configAddress + s_configSize - 1))
            return;
        MemoryAccessor<void> accessor = app->getMemory<void>(s_configAddress);
        const x86::reg8* config = static_cast<const x86::reg8*>(&accessor);
        if (!s_configKnown)
        {
            memcpy(s_configCopy, config, s_configSize);
            s_configKnown = true;
            return;
        }
        if (!memcmp(s_configCopy, config, s_configSize))
            return;
        std::string line;
        char buf[64];
        for (x86::reg32 i = 0; i < s_configSize;)
        {
            if (config[i] == s_configCopy[i])
            {
                ++i;
                continue;
            }
            x86::reg32 end = i;
            while (end < s_configSize && end - i < 16 && config[end] != s_configCopy[end])
                ++end;
            SDL_snprintf(buf, sizeof(buf), " +0x%03x:", unsigned(i));
            line += buf;
            for (x86::reg32 j = i; j < end; ++j)
            {
                SDL_snprintf(buf, sizeof(buf), " %02x>%02x", s_configCopy[j], config[j]);
                line += buf;
            }
            i = end;
            if (line.size() > 900)
                break;
        }
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "nfs2 settings changed:%s", line.c_str());
        memcpy(s_configCopy, config, s_configSize);
    }
}

void GlideRenderer::swap()
{
    watchConfig(m_renderer->m_application, m_frame);
    const Uint64 perfStart = SDL_GetTicksNS();
    {
        uint64_t lockWaitNs, lockWaitLongestNs;
        x86::reg32 lockWaitOwner;
        WinApplication::takeLockWait(lockWaitNs, lockWaitLongestNs, lockWaitOwner);
        if (s_glidePerf.lastSwap)
        {
            const Uint64 gap = perfStart - s_glidePerf.lastSwap;
            if (gap > s_glidePerf.maxGapNs)
                s_glidePerf.maxGapNs = gap;
            ++s_glidePerf.frameTimes[gap <= 20000000ull ? 0 : gap <= 36000000ull ? 1 : gap <= 60000000ull ? 2 : 3];
            if (gap > 60000000ull && s_glidePerf.slowFramesLogged < 8)
            {
                ++s_glidePerf.slowFramesLogged;
                SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                            "glide slow frame: %.0f ms (swap before it %.1f ms); waited %.1f ms for the game lock, longest %.1f ms "
                            "while thread %u held it; %u downloads, %u uploads, %u evicted",
                            gap / 1e6, s_glidePerf.lastSwapNs / 1e6, lockWaitNs / 1e6, lockWaitLongestNs / 1e6,
                            unsigned(lockWaitOwner), s_glidePerf.frameDownloads, s_glidePerf.frameUploads,
                            s_glidePerf.frameEvictions);
            }
        }
        s_glidePerf.frameDownloads = s_glidePerf.frameUploads = s_glidePerf.frameEvictions = 0;
    }
    s_glidePerf.lastSwap = perfStart;
    ageTextures();
    s_glidePerf.triangles += m_vertexCount / 3;
    s_glidePerf.drawCalls += unsigned(m_drawCalls.size()) + (m_vertexCount ? 1 : 0);
    m_renderer->setCurrent();
    uploadPending();
    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_renderer->m_texture, 0);
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
    SDL_GL_SetSwapInterval(mode ? (int)(mode->refresh_rate / 60) : 1);
    if (m_vertexCount)
    {
        flush();
        glViewport(0, 0, m_renderer->m_width, m_renderer->m_height);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, m_renderer->m_width, 0, m_renderer->m_height, 0, -65536.0f);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glUseProgram(m_shaderProgram);
        float matrix[16];
        glGetFloatv(GL_PROJECTION_MATRIX, matrix);
        glUniformMatrix4fv(m_transform, 1, GL_FALSE, matrix);
        glBindTexture(GL_TEXTURE_2D, m_atlas);
        glBindBuffer(GL_ARRAY_BUFFER, m_vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER, sizeof(GlVertex)*m_vertexCount, m_vertices, GL_STREAM_DRAW);
        glVertexAttribPointer(m_attributes[0], 3, GL_FLOAT, GL_FALSE, sizeof(GlVertex), 0);
        glEnableVertexAttribArray(m_attributes[0]);
        glVertexAttribPointer(m_attributes[1], 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlVertex), (const void*)(4*3));
        glEnableVertexAttribArray(m_attributes[1]);
        glVertexAttribPointer(m_attributes[2], 2, GL_FLOAT, GL_FALSE, sizeof(GlVertex), (const void*)(4*4));
        glEnableVertexAttribArray(m_attributes[2]);
        glVertexAttribPointer(m_attributes[3], 4, GL_FLOAT, GL_FALSE, sizeof(GlVertex), (const void*)(4*6));
        glEnableVertexAttribArray(m_attributes[3]);
        glVertexAttribPointer(m_attributes[4], 4, GL_FLOAT, GL_FALSE, sizeof(GlVertex), (const void*)(4*10));
        glEnableVertexAttribArray(m_attributes[4]);
        if (m_attributes[5] >= 0)
        {
            glVertexAttribPointer(m_attributes[5], 1, GL_FLOAT, GL_FALSE, sizeof(GlVertex), (const void*)(4*14));
            glEnableVertexAttribArray(m_attributes[5]);
        }
        x86::reg32 first = 0;
        for (std::vector<DrawCall>::const_iterator it = m_drawCalls.begin(); it != m_drawCalls.end(); ++it)
        {
            if (it->zTest)
            {
                glEnable(GL_DEPTH_TEST);
            }
            else
            {
                glDisable(GL_DEPTH_TEST);
            }
            glDepthMask(it->zBuffer ? GL_TRUE : GL_FALSE);
            if (it->alphaBlend)
            {
                glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
            }
            else
            {
                glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ZERO);
            }
            if (it->clip)
            {
                /* framebuffer row 0 is the top of the picture (Glide's upper-left origin) */
                glEnable(GL_SCISSOR_TEST);
                glScissor(it->clipRect[0], it->clipRect[1], it->clipRect[2] - it->clipRect[0], it->clipRect[3] - it->clipRect[1]);
            }
            else
            {
                glDisable(GL_SCISSOR_TEST);
            }
            glUniform4f(m_chromakeyUniform, float(it->chromakeyColor >> 16 & 0xff) / 255.f, float(it->chromakeyColor >> 8 & 0xff) / 255.f,
                        float(it->chromakeyColor & 0xff) / 255.f, it->chromakey ? 1.f : 0.f);
            glUniform3f(m_fogColorUniform, float(it->fogColor >> 16 & 0xff) / 255.f, float(it->fogColor >> 8 & 0xff) / 255.f,
                        float(it->fogColor & 0xff) / 255.f);
            glDrawArrays(GL_TRIANGLES, first, it->lastTriangle-first);
            first = it->lastTriangle;
        }
        m_drawCalls.clear();
        glDisable(GL_SCISSOR_TEST);
    }
    ++m_frame;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(0);
    glFlush();
    glBindTexture(GL_TEXTURE_2D, m_renderer->m_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    m_renderer->present();
    m_renderer->clearCurrent();
    m_vertexCount = 0;

    const Uint64 perfEnd = SDL_GetTicksNS();
    s_glidePerf.swapNs += perfEnd - perfStart;
    s_glidePerf.lastSwapNs = perfEnd - perfStart;
    ++s_glidePerf.frames;
    if (!s_glidePerf.windowStart)
        s_glidePerf.windowStart = perfEnd;
    else if (perfEnd - s_glidePerf.windowStart >= 5000000000ull && s_glidePerf.frames)
    {
        const double seconds = (perfEnd - s_glidePerf.windowStart) / 1e9;
        const unsigned f = s_glidePerf.frames;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "perf glide: %.1f frames/s, longest frame %.0f ms; per frame: %u triangles, %u draw calls, "
                    "swap %.2f ms, %.1f texture uploads (%.2f ms), %.1f unchanged downloads skipped",
                    f / seconds, s_glidePerf.maxGapNs / 1e6, s_glidePerf.triangles / f, s_glidePerf.drawCalls / f,
                    s_glidePerf.swapNs / 1e6 / f, double(s_glidePerf.uploads) / f, s_glidePerf.uploadNs / 1e6 / f,
                    double(s_glidePerf.skippedUploads) / f);
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "perf glide textures: per frame %.1f uploads of 256, %.1f of 128, %.1f of 64, %.1f smaller; "
                    "%.1f evicted from the atlas; hashing %.2f ms; %u textures cached",
                    double(s_glidePerf.uploadsBySize[0]) / f, double(s_glidePerf.uploadsBySize[1]) / f,
                    double(s_glidePerf.uploadsBySize[2]) / f, double(s_glidePerf.uploadsBySize[3]) / f,
                    double(s_glidePerf.evictions) / f, s_glidePerf.hashNs / 1e6 / f, unsigned(m_textureCache.size()));
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "perf glide frame times: %u up to 20 ms, %u up to 36 ms, %u up to 60 ms, %u longer; %u old textures dropped",
                    s_glidePerf.frameTimes[0], s_glidePerf.frameTimes[1], s_glidePerf.frameTimes[2], s_glidePerf.frameTimes[3],
                    s_glidePerf.agedOut);
        WinApplication::profileReport();
        const Uint64 lastSwap = s_glidePerf.lastSwap;
        const Uint64 lastSwapNs = s_glidePerf.lastSwapNs;
        s_glidePerf = GlidePerf();
        s_glidePerf.lastSwapNs = lastSwapNs;
        s_glidePerf.windowStart = perfEnd;
        s_glidePerf.lastSwap = lastSwap;
    }
}

x86::reg32 GlideRenderer::textureMemStart(x86::reg32 tmu)
{
    return m_tmus[tmu]->textureMemStart() + sizeof(GlTextureSlot*);
}

x86::reg32 GlideRenderer::textureMemEnd(x86::reg32 tmu)
{
    return m_tmus[tmu]->textureMemEnd();
}

x86::reg32 GlideRenderer::getTextureMemSize(x86::reg32 /*largeMipmapSize*/, x86::reg32 /*smallMipmapSize*/, TextureFormat /*format*/)
{
    return sizeof(GlTextureSlot*);
}

void GlideRenderer::setZWrite(bool enable)
{
    if (enable != m_zBuffer)
    {
        flush();
        m_zBuffer = enable;
    }
}

void GlideRenderer::setZTest(bool enable)
{
    if (enable != m_zTest)
    {
        flush();
        m_zTest = enable;
    }
}

void GlideRenderer::setAlphaBlendDst(AlphaBlend method)
{
    if (m_alphaBlend != (method == AB_1mSrcAlpha))
    {
        flush();
        m_alphaBlend = method == AB_1mSrcAlpha;
    }
}

void GlideRenderer::setColorFactor(float colorFactor)
{
    m_colorFactor = colorFactor;
}

void GlideRenderer::setAlphaFactor(float alphaFactor)
{
    m_alphaFactor = alphaFactor;
}

void GlideRenderer::setTexture(x86::reg32 tmu, x86::reg32 address)
{
    NFS2_ASSERT(tmu == 0);
    GlTextureSlot** info = m_tmus[tmu]->getTextureInfo(address);
    if (!*info)
        return;
    m_textureOffsetW = 256 >> (*info)->lod;
    m_textureOffsetX = (*info)->x;
    m_textureOffsetY = (*info)->y;
    std::unordered_map<x86::reg32, uint64_t>::const_iterator known = m_textureHash.find(address);
    if (known != m_textureHash.end())
    {
        std::unordered_map<uint64_t, CachedTexture>::iterator cached = m_textureCache.find(known->second);
        if (cached != m_textureCache.end())
            cached->second.lastFrame = m_frame;
    }
}

void GlideRenderer::setTextureData(x86::reg32 tmu, x86::reg32 address, const void* data,
                                   x86::reg32 largeMipmap, x86::reg32 smallMipmap, TextureFormat format)
{
    NFS2_ASSERT(tmu == 0);
    const Uint64 uploadStart = SDL_GetTicksNS();
    x86::reg32 largeMipmapSize = 256 >> largeMipmap;
    x86::reg32 smallMipmapSize = 256 >> smallMipmap;

    GlTextureSlot** info = m_tmus[tmu]->getTextureInfo(address);
    ++s_glidePerf.frameDownloads;
    {
        /* Skip a download whose texture is already there: menus download the same textures into the same place
           every frame (several hundred per frame in the NFS II SE 3Dfx menus, each one a GL upload). */
        const size_t bytes = size_t(largeMipmapSize) * largeMipmapSize * (format == TF_ARGB_8888 ? 4 : 2);
        uint64_t hash = 0xcbf29ce484222325ull ^ (uint64_t(format) << 8) ^ (uint64_t(largeMipmap) << 16);
        const uint64_t* words = reinterpret_cast<const uint64_t*>(data);
        size_t i = 0;
        for (; i + 8 <= bytes; i += 8)
            hash = (hash ^ words[i / 8]) * 0x100000001b3ull;
        for (const x86::reg8* tail = reinterpret_cast<const x86::reg8*>(data); i < bytes; ++i)
            hash = (hash ^ tail[i]) * 0x100000001b3ull;
        hash ^= hash >> 29;
        hash *= 0xbf58476d1ce4e5b9ull;
        hash ^= hash >> 32;
        s_glidePerf.hashNs += SDL_GetTicksNS() - uploadStart;
        std::unordered_map<x86::reg32, uint64_t>::iterator known = m_textureHash.find(address);
        if (*info && known != m_textureHash.end() && known->second == hash)
        {
            ++s_glidePerf.skippedUploads;
            return;
        }
        /* The texture that was at this address stays in the atlas: triangles of this frame that still use it are only
           drawn at grBufferSwap. Freeing it right away handed its place to the next download, and the menus (which
           download a texture, draw a quad, download the next one into the same address, ...) showed only the last one. */
        if (known != m_textureHash.end())
        {
            std::unordered_map<uint64_t, CachedTexture>::iterator old = m_textureCache.find(known->second);
            if (old != m_textureCache.end() && old->second.refs)
                --old->second.refs;
        }
        m_textureHash[address] = hash;
        std::unordered_map<uint64_t, CachedTexture>::iterator cached = m_textureCache.find(hash);
        if (cached != m_textureCache.end())
        {
            /* the same picture was uploaded before (to this or another address): use it */
            ++cached->second.refs;
            cached->second.lastFrame = m_frame;
            *info = cached->second.slot;
            ++s_glidePerf.skippedUploads;
            return;
        }
        GlTextureSlot* slot = m_tmus[tmu]->reserveTextureSlot(largeMipmap);
        for (int pass = 0; !slot && pass < 2; ++pass)
        {
            /* atlas full: drop textures no address refers to, first those not used in this frame */
            for (std::unordered_map<uint64_t, CachedTexture>::iterator it = m_textureCache.begin(); it != m_textureCache.end();)
            {
                if (!it->second.refs && (pass || it->second.lastFrame != m_frame))
                {
                    m_tmus[tmu]->returnTextureSlot(it->second.slot);
                    it = m_textureCache.erase(it);
                    ++s_glidePerf.evictions;
                    ++s_glidePerf.frameEvictions;
                }
                else
                {
                    ++it;
                }
            }
            slot = m_tmus[tmu]->reserveTextureSlot(largeMipmap);
        }
        if (!slot)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "glide: texture atlas full, texture at 0x%x not uploaded", (unsigned) address);
            *info = nullptr;
            m_textureHash.erase(address);
            return;
        }
        m_textureCache[hash] = CachedTexture{slot, 1, m_frame};
        ++s_glidePerf.uploadsBySize[largeMipmap < 3 ? largeMipmap : 3];
        *info = slot;
    }

    x86::reg32 x = (*info)->x;
    x86::reg32 y = (*info)->y;
    m_pendingUploads.push_back(PendingUpload{x, y, largeMipmapSize, std::vector<x86::reg32>(size_t(largeMipmapSize) * largeMipmapSize)});
    x86::reg32* textureData = m_pendingUploads.back().pixels.data();
    x86::reg32 lod = 0;
    for (; largeMipmapSize >= smallMipmapSize; ++lod, largeMipmapSize >>= 1)
    {
        const x86::reg16* pixelData = reinterpret_cast<const x86::reg16*>(data);
        for (x86::reg32 i = 0; i < largeMipmapSize*largeMipmapSize; ++i)
        {
            textureData[i] = 0;
            switch(format)
            {
            case TF_RGB_565:
                textureData[i] = ((pixelData[i] & 0xf800) << 16)
                               | ((pixelData[i] & 0x07e0) << 13)
                               | ((pixelData[i] & 0x001f) << 11)
                               | 0xff;
                break;
            case TF_ARGB_1555:
                textureData[i] = (((pixelData[i] & 0x7c00) >> 10) * 0xff / 0x1f) << 24
                               | (((pixelData[i] & 0x03e0) >> 5) * 0xff / 0x1f)  << 16
                               | (((pixelData[i] & 0x001f) >> 0) * 0xff / 0x1f)  << 8
                               | ((pixelData[i] & 0x8000) ? 0xff : 0x00);
                break;
            case TF_ARGB_8888:
                {
                    const x86::reg32 argb = reinterpret_cast<const x86::reg32*>(data)[i];
                    textureData[i] = (argb << 8) | (argb >> 24);
                    break;
                }
            case TF_ARGB_4444:
                {
                    x86::reg8 r = pixelData[i] >> 8  & 0xf;
                    x86::reg8 g = pixelData[i] >> 4  & 0xf;
                    x86::reg8 b = pixelData[i]       & 0xf;
                    x86::reg8 a = pixelData[i] >> 12 & 0xf;
                    textureData[i] = r << 28
                                   | r << 24
                                   | g << 20
                                   | g << 16
                                   | b << 12
                                   | b << 8
                                   | a << 4
                                   | a;
                    break;
                    }
            default:
                NFS2_ASSERT(false);
            }
        }
        data = pixelData + largeMipmapSize * largeMipmapSize;
        break;
    }
    for (x86::reg32 mmSize = largeMipmapSize; mmSize >= 1; ++lod, mmSize >>= 1)
    {
        /* TODO */
        //glTexSubImage2D(GL_TEXTURE_2D, lod, 0, 0, mmSize, mmSize, GL_RGBA, GL_UNSIGNED_INT_8_8_8_8, textureData);
    }
    ++s_glidePerf.uploads;
    ++s_glidePerf.frameUploads;
    s_glidePerf.uploadNs += SDL_GetTicksNS() - uploadStart;
}

void GlideRenderer::ageTextures()
{
    /* Drop textures that no address refers to and that were not drawn for a while, a few hundred frames at a time.
       Otherwise the cache only shrank when the atlas was full, and then thousands of textures went at once. */
    static const uint64_t s_ageFrames = 600;
    if (m_frame % 60 != 0 || m_frame < s_ageFrames)
        return;
    for (std::unordered_map<uint64_t, CachedTexture>::iterator it = m_textureCache.begin(); it != m_textureCache.end();)
    {
        if (!it->second.refs && it->second.lastFrame + s_ageFrames < m_frame)
        {
            m_tmus[0]->returnTextureSlot(it->second.slot);
            it = m_textureCache.erase(it);
            ++s_glidePerf.agedOut;
        }
        else
        {
            ++it;
        }
    }
}

void GlideRenderer::uploadPending()
{
    /* the GL context is current */
    if (m_pendingUploads.empty())
        return;
    const Uint64 start = SDL_GetTicksNS();
    glBindTexture(GL_TEXTURE_2D, m_atlas);
    for (const PendingUpload& upload : m_pendingUploads)
        glTexSubImage2D(GL_TEXTURE_2D, 0, upload.x, upload.y, upload.size, upload.size, GL_RGBA, GL_UNSIGNED_INT_8_8_8_8,
                        upload.pixels.data());
    m_pendingUploads.clear();
    s_glidePerf.uploadNs += SDL_GetTicksNS() - start;
}

void GlideRenderer::setClip(int minX, int minY, int maxX, int maxY)
{
    const bool clip = true;
    if (clip != m_clip || minX != m_clipRect[0] || minY != m_clipRect[1] || maxX != m_clipRect[2] || maxY != m_clipRect[3])
    {
        flush();
        m_clip = clip;
        m_clipRect[0] = minX;
        m_clipRect[1] = minY;
        m_clipRect[2] = maxX;
        m_clipRect[3] = maxY;
    }
}

void GlideRenderer::setChromakey(bool enable, x86::reg32 color)
{
    color &= 0xffffff;
    if (enable != m_chromakey || (enable && color != m_chromakeyColor))
    {
        flush();
        m_chromakey = enable;
        m_chromakeyColor = color;
    }
}

void GlideRenderer::setWBuffer(bool enable)
{
    m_wBuffer = enable;
}

void GlideRenderer::setFog(bool enable, const x86::reg8* table, x86::reg32 color)
{
    color &= 0xffffff;
    if (enable && color != m_fogColor)
    {
        flush();
        m_fogColor = color;
    }
    m_fog = enable;
    if (table)
        memcpy(m_fogTable, table, sizeof(m_fogTable));
}

/* Glide's fog table is indexed by w; entry i is for w = 2^(3 + i/4) / (8 - i%4) (guFogTableIndexToW) */
static float fogTableW(int i)
{
    return float((1 << (3 + (i >> 2)))) / float(8 - (i & 3));
}

static float fogFromTable(const x86::reg8* table, float oow)
{
    if (oow <= 0.f)
        return table[63] / 255.f;
    const float w = 1.f / oow;
    if (w <= fogTableW(0))
        return table[0] / 255.f;
    for (int i = 0; i < 63; ++i)
    {
        const float w0 = fogTableW(i), w1 = fogTableW(i + 1);
        if (w < w1)
        {
            const float t = (w - w0) / (w1 - w0);
            return (table[i] + (table[i + 1] - table[i]) * t) / 255.f;
        }
    }
    return table[63] / 255.f;
}

void GlideRenderer::addVertex(const GrVertex* v)
{
    GlVertex& o = m_vertices[m_vertexCount];
    o.x = v->x;
    o.y = v->y;
    /* games add 3 << 18 to x and y so the hardware snaps them to its sub-pixel grid; it only keeps the low bits */
    if (o.x >= 524288.f)
        o.x -= 786432.f;
    if (o.y >= 524288.f)
        o.y -= 786432.f;
    if (m_wBuffer)
    {
        /* W-buffer: depth from 1/w, which interpolates linearly across the screen like the hardware does */
        const float oow = v->oow > 1.f ? 1.f : (v->oow < 0.f ? 0.f : v->oow);
        o.z = 65535.f * (1.f - oow);
    }
    else
    {
        NFS2_ASSERT(65535.f - v->ooz >= 0.f);
        NFS2_ASSERT(65535.f - v->ooz <= 65535.f);
        o.z = v->ooz;
    }
    o.color = (x86::reg8)(v->r)
            | (x86::reg8)(v->g) << 8
            | (x86::reg8)(v->b) << 16
            | (x86::reg8)(v->a) << 24;
    o.u = v->tmuvtx[0].sow;
    o.v = v->tmuvtx[0].tow;
    o.colorCombine = m_colorFactor;
    o.alphaCombine = m_alphaFactor;
    o.atlasSize = s_atlasSize;
    o.texWrap = 1.f;
    o.u2 = v->oow;
    o.width = float(m_textureOffsetW);
    o.offX = float(m_textureOffsetX);
    o.offY = float(m_textureOffsetY);
    o.fog = m_fog ? fogFromTable(m_fogTable, v->oow) : 0.f;
    m_vertexCount++;
}

void GlideRenderer::drawTriangle(const GrVertex* a, const GrVertex* b, const GrVertex* c)
{
    if (m_vertexCount + 3 >= s_maxVertexCount)
        return;
    addVertex(a);
    addVertex(b);
    addVertex(c);
}

}
