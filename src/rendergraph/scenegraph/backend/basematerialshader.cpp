#include "backend/basematerialshader.h"

#include <QSGTexture>

#include "rendergraph/material.h"

using namespace rendergraph;

bool BaseMaterialShader::updateUniformData(RenderState& state,
        QSGMaterial* newMaterial,
        QSGMaterial* oldMaterial) {
    // updateUniformsByteArray() now always uploads the material's uniform cache, whose first
    // 64 bytes (the matrix slot) are never filled. So the matrix must be written every time
    // too, not only when Qt flags it dirty, or the node is drawn with a zero matrix and
    // disappears (seen as the play position marker vanishing from the waveform).
    static_cast<Material*>(newMaterial)->updateUniformsByteArray(state.uniformData());
    QByteArray* buf = state.uniformData();

    const QMatrix4x4 m = state.combinedMatrix();
    memcpy(buf->data(), m.constData(), 64);

    return true;
}

/// Override for QSGMaterialShader; this function is called by the Qt scene graph to prepare use of
/// sampled images in the shader, typically in the form of combined image samplers.
void BaseMaterialShader::updateSampledImage(RenderState& state,
        int binding,
        QSGTexture** texture,
        QSGMaterial* newMaterial,
        QSGMaterial* oldMaterial) {
    if (!newMaterial || !static_cast<Material*>(newMaterial)->texture(binding)) {
        *texture = nullptr;
        return;
    }
    *texture = static_cast<Material*>(newMaterial)->texture(binding)->backendTexture();
    (*texture)->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
}
