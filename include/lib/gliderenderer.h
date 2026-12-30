#ifndef LIB_GLIDERENDERER_H_
#define LIB_GLIDERENDERER_H_

#include <lib/winapp.h>
#include <winapi/types.h>
#include <unordered_map>
#include <vector>

namespace win32
{

class Renderer;
class GlideTMU;
struct GlTextureSlot;

/* NFS II SE: report a Voodoo Graphics board and use the features NFS III does without */
extern bool g_voodooGraphics;

enum TextureFormat
{
    TF_RGB_565,
    TF_ARGB_1555,
    TF_ARGB_4444,
    TF_ARGB_8888,
};

enum AlphaBlend
{
    AB_1mSrcAlpha,
    AB_1
};

static const x86::reg32 RENDERER_NUM_TMU    = 2;

struct GrTmuVertex
{
    float  sow;
    float  tow;
    float  oow;
};

struct GrVertex
{
    float x, y, z;
    float r, g, b;
    float ooz;
    float a;
    float oow;
    GrTmuVertex  tmuvtx[RENDERER_NUM_TMU];
};

struct GlVertex;

struct DrawCall
{
    x86::reg32 lastTriangle;
    bool zTest;
    bool zBuffer;
    bool alphaBlend;
    bool clip;
    bool chromakey;
    int clipRect[4];
    x86::reg32 chromakeyColor;
    x86::reg32 fogColor;
    bool clear;             /* clears the clip rectangle instead of drawing */
    x86::reg32 clearColor;
};

struct CachedTexture
{
    GlTextureSlot*  slot;
    x86::reg32      refCount;
    x86::reg64      lastFrame;
};

struct PendingUpload
{
    x86::reg32              x;
    x86::reg32              y;
    x86::reg32              size;
    std::vector<x86::reg32> pixels;
};

class GlideRenderer: public GenericResource
{
public:
    GlideRenderer(Renderer* renderer);
    ~GlideRenderer();

    void clear(x86::reg32 color);
    void swap();
    void render(x86::reg32 buffer);
    x86::reg32 textureMemStart(x86::reg32 tmu);
    x86::reg32 textureMemEnd(x86::reg32 tmu);
    x86::reg32 getTextureMemSize(x86::reg32 tmu, x86::reg32 largeMipmapSize, TextureFormat format);
    void setZWrite(bool enable);
    void setZTest(bool enable);
    void setAlphaBlendDst(AlphaBlend method);
    void setColorFactor(float colorFactor);
    void setAlphaFactor(float alphaFactor);
    void setTexture(x86::reg32 tmu, x86::reg32 address);
    void setTextureData(x86::reg32 tmu, x86::reg32 address, const void* data,
                        x86::reg32 largeMipmap, x86::reg32 smallMimmap, TextureFormat format);
    void drawTriangle(const GrVertex* a, const GrVertex* b, const GrVertex* c);
    void setClip(int minX, int minY, int maxX, int maxY);
    void setChromakey(bool enable, x86::reg32 color);
    void setWBuffer(bool enable);
    void setTextureWrap(bool wrap);
    void setFog(bool enable, const x86::reg8* table, x86::reg32 color);
    
private:
    void compileShaders();
    void uploadTextures();
    void addVertex(const GrVertex* a);
    void flush();

private:
    Renderer*               m_renderer;
    unsigned int            m_depthBuffer;
    unsigned int            m_framebuffer;
    GlVertex*               m_vertices;
    x86::reg32              m_vertexCount;
    std::vector<DrawCall>   m_drawCalls;
    unsigned int            m_vertexBuffer;
    unsigned int            m_vertexArray;
    unsigned int            m_shaderProgram;
    unsigned int            m_atlas;
    int                     m_attributes[6];
    int                     m_transform;
    //int                     m_textureBind;
    x86::reg32              m_textureOffsetX;
    x86::reg32              m_textureOffsetY;
    x86::reg32              m_textureOffsetW;
    float                   m_colorFactor;
    float                   m_alphaFactor;
    bool                    m_zBuffer;
    bool                    m_zTest;
    bool                    m_alphaBlend;
    bool                    m_clip;
    int                     m_clipRect[4];
    bool                    m_chromakey;
    x86::reg32              m_chromakeyColor;
    bool                    m_wBuffer;
    bool                    m_textureWrap;
    bool                    m_fog;
    x86::reg8               m_fogTable[64];
    x86::reg32              m_fogColor;
    int                     m_chromakeyUniform;
    int                     m_fogColorUniform;
    GlideTMU*               m_tmus[2];
    x86::reg64              m_frame;
    std::vector<PendingUpload>                      m_pendingUploads;
    std::unordered_map<x86::reg32, x86::reg64>      m_textureHashes;
    std::unordered_map<x86::reg64, CachedTexture>   m_textureCache;
};

}

#endif
