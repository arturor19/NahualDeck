#include "rendergraph/material.h"
#include "rendergraph/materialshader.h"

using namespace rendergraph;

bool BaseMaterial::updateUniformsByteArray(QByteArray* buf) {
    auto pThis = static_cast<Material*>(this);
    // Always upload the uniforms (a few bytes) instead of only when they changed.
    // Qt may hand us a uniform buffer that was last filled by another material of the
    // same type (e.g. the loop range and the beat lines both use UniColorMaterial); with
    // a "dirty" shortcut the material would then be drawn with the other one's color,
    // which showed up as the loop flickering between green and red once the waveform
    // nodes stopped being rebuilt every frame.
    pThis->clearUniformsCacheDirty();
    memcpy(buf->data(), pThis->uniformsCache().data(), pThis->uniformsCache().size());
    return true;
}

int BaseMaterial::compare(const QSGMaterial* other) const {
    auto pThis = static_cast<const Material*>(this);
    return pThis->compare(static_cast<const Material*>(other));
}

QSGMaterialShader* BaseMaterial::createShader(QSGRendererInterface::RenderMode) const {
    // Note: this looks like a leak but it isn't: we pass ownership to Qt.
    // Qt will cache and reuse the shader for all Material of the same type.
    // TODO make sure that RenderMode is always the same.
    auto pThis = static_cast<const Material*>(this);
    auto pShader = pThis->createShader().release();
    return pShader;
}
