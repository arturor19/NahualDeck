#pragma once

#include <QColor>
#include <memory>
#include <vector>

#include "audio/frame.h"
#include "audio/types.h"
#include "rendergraph/geometrynode.h"
#include "util/class.h"
#include "waveform/waveform.h"
#include "waveform/renderers/waveformrendererabstract.h"

class ControlProxy;
class QDomNode;
class SkinContext;

namespace allshader {
class WaveformRenderBeat;
} // namespace allshader

class allshader::WaveformRenderBeat final
        : public QObject,
          public ::WaveformRendererAbstract,
          public rendergraph::GeometryNode {
    Q_OBJECT
  public:
    explicit WaveformRenderBeat(WaveformWidgetRenderer* waveformWidget,
            ::WaveformRendererAbstract::PositionSource type =
                    ::WaveformRendererAbstract::Play);

    // Pure virtual from WaveformRendererAbstract, not used
    void draw(QPainter* painter, QPaintEvent* event) override final;

    void setup(const QDomNode& node, const SkinContext& skinContext) override;

    // Virtuals for rendergraph::Node
    void preprocess() override;

  public slots:
    void setColor(const QColor& color) {
        m_color = color;
    }

  private:
    QColor m_color;
    bool m_isSlipRenderer;
    rendergraph::GeometryNode* m_pBarNode{nullptr};
    // Kick drum marks: onsets of the low band, found once per waveform
    rendergraph::GeometryNode* m_pKickNode{nullptr};
    // Beat numbers of the beat grid editor: a dark box per beat and a digit made of
    // rectangles, yellow for the first beat of the bar
    rendergraph::GeometryNode* m_pNumberBoxNode{nullptr};
    rendergraph::GeometryNode* m_pNumberNode{nullptr};
    rendergraph::GeometryNode* m_pFirstNumberNode{nullptr};
    std::unique_ptr<ControlProxy> m_pShowNumbers;
    std::unique_ptr<ControlProxy> m_pPreview;
    bool m_editorControlsResolved{false};
    ConstWaveformPointer m_pKickWaveform;
    int m_kickWaveformSize{0};
    std::vector<double> m_kickFrames;
    std::unique_ptr<ControlProxy> m_pShowKickMarks;
    bool m_showKickMarksResolved{false};

    void updateKickOnsets(const ConstWaveformPointer& pWaveform, mixxx::audio::SampleRate sampleRate);
    void updateKickNode(::WaveformRendererAbstract::PositionSource positionType,
            mixxx::audio::FramePos startPosition,
            mixxx::audio::FramePos endPosition,
            float devicePixelRatio);

    bool preprocessInner();
    /// Frames the beat lines are drawn away from where they are (beat grid editor)
    double previewFrames();
    void clearNumbers();
    void updateNumberNodes(::WaveformRendererAbstract::PositionSource positionType,
            mixxx::audio::FramePos startPosition,
            mixxx::audio::FramePos endPosition,
            double previewOffset,
            float devicePixelRatio);

    DISALLOW_COPY_AND_ASSIGN(WaveformRenderBeat);
};
