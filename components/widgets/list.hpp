#ifndef OPENMW_COMPONENTS_WIDGETS_LIST_HPP
#define OPENMW_COMPONENTS_WIDGETS_LIST_HPP

#include <MyGUI_ScrollView.h>

namespace Gui
{
    /**
     * \brief a very simple list widget that supports word-wrapping entries
     * \note if the width or height of the list changes, you must call adjustSize() method
     */
    class MWList : public MyGUI::Widget
    {
        MYGUI_RTTI_DERIVED(MWList)
    public:
        MWList();

        typedef MyGUI::delegates::MultiDelegate<const std::string&, int> EventHandle_StringInt;
        typedef MyGUI::delegates::MultiDelegate<MyGUI::Widget*> EventHandle_Widget;

        /**
         * Event: Item selected with the mouse.
         * signature: void method(std::string itemName, int index)
         */
        EventHandle_StringInt eventItemSelected;

        /**
         * Event: Item selected with the mouse.
         * signature: void method(MyGUI::Widget* sender)
         */
        EventHandle_Widget eventWidgetSelected;

        /**
         * Call after the size of the list changed, or items were inserted/removed
         */
        void adjustSize();

        void sort();
        void addItem(std::string_view name, int verticalPadding = 0);
        void addSeparator(); ///< add a seperator between the current and the next item.
        void removeItem(const std::string& name);
        size_t getItemCount();
        const std::string& getItemNameAt(size_t at); ///< \attention if there are separators, this method will return ""
                                                     ///< at the place where the separator is
        void clear();

        MyGUI::Button* getItemWidget(std::string_view name);
        ///< get widget for an item name, useful to set up tooltip

        void scrollToTop();
        void setViewOffset(int offset);

        /**
         * Scroll by the smallest amount that brings the item at \a index (including its vertical
         * padding) fully inside the visible area. Does nothing if it is already fully visible.
         * \note relies on the widgets laid out by redraw(), so it is a no-op before the first draw.
         */
        void scrollToItem(size_t index);

        /// Scroll so the last item is at the bottom of the visible area.
        void scrollToBottom();

        void setPropertyOverride(std::string_view key, std::string_view value) override;

    protected:
        void initialiseOverride() override;

        void redraw(bool scrollbarShown = false);

        void onMouseWheelMoved(MyGUI::Widget* sender, int rel);
        void onItemSelected(MyGUI::Widget* sender);

    private:
        /// Clamp \a position to the scrollable range and apply it.
        void setScrollPosition(int position);

        MyGUI::ScrollView* mScrollView;
        MyGUI::Widget* mClient;
        std::string mListItemSkin;

        struct ListItemData
        {
            std::string mName;
            int mVPadding;

            ListItemData(std::string_view name, int verticalPadding)
                : mName(name)
                , mVPadding(verticalPadding)
            {
            }
        };
        std::vector<ListItemData> mItems;

        int mItemHeight; // height of all items
    };
}

#endif
