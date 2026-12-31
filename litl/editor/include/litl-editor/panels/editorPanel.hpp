#ifndef LITL_EDITOR_PANEL_H__
#define LITL_EDITOR_PANEL_H__

#include "litl-editor/editorContext.hpp"

namespace litl
{
    class ServiceProvider;
}

namespace litl::editor
{
    class EditorPanel
    {
    public:

        virtual void setup(ServiceProvider& services) noexcept = 0;
        virtual void draw(EditorContext& context) noexcept = 0;
        void setCanClose(bool& closeFlag) noexcept { m_pCloseFlag = &closeFlag; }

    protected:

        bool* m_pCloseFlag;
    };
}

#endif