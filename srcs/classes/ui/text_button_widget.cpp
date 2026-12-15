#include "classes/ui/text_button_widget.hpp"

ui::TextButtonWidget::TextButtonWidget(const std::string &text, Rectangle bounds, Color color, int fontSize)
    : m_text(text), m_bounds(bounds), m_color(color), m_fontSize(fontSize) {
}

void ui::TextButtonWidget::setText(const std::string &newText) {
    m_text = newText;
}

void ui::TextButtonWidget::setBounds(Rectangle newBounds) {
    m_bounds = newBounds;
}

void ui::TextButtonWidget::setColor(Color newColor) {
    m_color = newColor;
}

bool ui::TextButtonWidget::update() {
    m_hovered = CheckCollisionPointRec(GetMousePosition(), m_bounds);
    m_down = m_hovered && IsMouseButtonDown(MOUSE_LEFT_BUTTON);
    return m_hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
}

void ui::TextButtonWidget::draw() {
    const Color drawColor = ColorAlpha(m_color, 0.4f + (m_hovered + (m_hovered && m_down)) * 0.2f);

    DrawRectangleRec(m_bounds, drawColor);
    DrawRectangleLinesEx(m_bounds, 2, m_color);

    const int textWidth = MeasureText(m_text.c_str(), m_fontSize);
    DrawText(
        m_text.c_str(),
        m_bounds.x + m_bounds.width / 2 - textWidth / 2,
        m_bounds.y + m_bounds.height / 2 - m_fontSize / 2,
        m_fontSize,
        m_color
    );
}
