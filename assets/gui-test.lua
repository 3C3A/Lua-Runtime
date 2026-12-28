-- Lua Runtime: broad Win32 GUI module demonstration
local gui = require("gui")

local window = assert(gui.createWindow("Lua Runtime - Complete GUI Demo", 980, 700),
    "could not create main window")
gui.centerWindow(window)
gui.setMinimumSize(window, 820, 600)

local heading = gui.createLabel(window, "Win32 GUI module", 18, 12, 420, 32)
gui.setFont(heading, "Segoe UI", 17, true)

local status = gui.createStatusBar(window, "Ready")
local elapsed = 0
local timer = gui.setTimer(window, 1000)

gui.onTimer(window, function(hwnd, id)
    if id == timer then
        elapsed = elapsed + 1
        gui.setStatusText(status, "Running: " .. elapsed .. " sec")
    end
end)

-- Menus and command routing
local mainMenu = gui.createMenu()
local fileMenu = gui.createPopupMenu()
gui.appendMenu(fileMenu, 1001, "About")
gui.appendSeparator(fileMenu)
gui.appendMenu(fileMenu, 1002, "Exit")
gui.appendSubMenu(mainMenu, fileMenu, "File")
gui.setMenu(window, mainMenu)
gui.onCommand(window, 1001, function()
    gui.messageBox("Lua 5.5.1 Win32 module", "About")
end)
gui.onCommand(window, 1002, function()
    gui.closeWindow(window)
end)

-- Text controls, checkbox, radio, combo box and input events
local nameLabel = gui.createLabel(window, "Name", 20, 60, 70, 24)
local nameEdit = gui.createEdit(window, "Lua", 90, 56, 210, 28)
local greet = gui.createDefaultButton(window, "Greet", 310, 56, 90, 28)
local result = gui.createLabel(window, "Enter a name and press Greet.", 20, 92, 520, 26)

gui.onClick(greet, function()
    gui.setText(result, "Hello, " .. gui.getText(nameEdit) .. "!")
end)
gui.onInput(nameEdit, function()
    -- EN_UPDATE is raised while the user edits the text.
end)

local check = gui.createCheckBox(window, "Enable feature", 20, 128, 160, 24)
gui.onChange(check, function(_, checked)
    gui.setText(result, "Feature enabled: " .. tostring(checked == 1))
end)
local radioA = gui.createRadioButton(window, "Option A", 190, 128, 100, 24, gui.WS_GROUP)
local radioB = gui.createRadioButton(window, "Option B", 295, 128, 100, 24)
gui.setCheck(radioA, true)

gui.createLabel(window, "Language", 20, 164, 80, 22)
local combo = gui.createComboBox(window, "", 100, 160, 200, 180)
for _, item in ipairs({"Lua", "C++", "Assembly", "Python"}) do
    gui.addItem(combo, item)
end
gui.setSelection(combo, 1)
gui.onSelect(combo, function(_, index)
    gui.setText(result, "Language index: " .. tostring(index))
end)

-- Range controls
local trackLabel = gui.createLabel(window, "Trackbar: 25", 20, 205, 160, 22)
local track = gui.createTrackBar(window, "", 20, 228, 340, 42)
gui.setRange(track, 0, 100)
gui.setValue(track, 25)
local progress = gui.createProgressBar(window, "", 20, 273, 340, 22)
gui.setRange(progress, 0, 100)
gui.setValue(progress, 25)
gui.onChange(track, function(_, value)
    gui.setValue(progress, value)
    gui.setText(trackLabel, "Trackbar: " .. tostring(value))
end)

-- TreeView and ListView
local tree = gui.createTreeView(window, "", 390, 56, 250, 220)
local root = gui.treeAddItem(tree, "Project")
local src = gui.treeAddItem(tree, "Source", root)
gui.treeAddItem(tree, "main.lua", src)
gui.treeAddItem(tree, "gui.lua", src)
gui.treeAddItem(tree, "Resources", root)
gui.treeAddItem(tree, "icon.ico", root)
gui.onSelect(tree, function(_, item)
    local text = gui.treeGetText(tree, item)
    gui.setText(result, "Tree selection: " .. tostring(text))
end)

local tableView = gui.createListView(window, "", 660, 56, 290, 220)
gui.listViewAddColumn(tableView, "Name", 165)
gui.listViewAddColumn(tableView, "Type", 95)
local row = gui.listViewAddItem(tableView, "hello.lua")
gui.listViewSetSubItem(tableView, row, 2, "Lua")
row = gui.listViewAddItem(tableView, "gui.dll")
gui.listViewSetSubItem(tableView, row, 2, "Module")
row = gui.listViewAddItem(tableView, "data.bin")
gui.listViewSetSubItem(tableView, row, 2, "RCDATA")
gui.onSelect(tableView, function(_, index)
    gui.setText(result, "ListView row: " .. tostring(index))
end)

-- Date/time and up-down controls
local dateLabel = gui.createLabel(window, "Date", 390, 292, 60, 22)
local dateControl = gui.createDateTime(window, "", 450, 288, 190, 28)
gui.setDate(dateControl, 2026, 12, 27)
gui.onChange(dateControl, function()
    local year, month, day = gui.getDate(dateControl)
    gui.setText(result, string.format("Date: %04d-%02d-%02d", year, month, day))
end)

local spinEdit = gui.createEdit(window, "5", 660, 290, 80, 26)
local spin = gui.createUpDown(window, "", 740, 290, 22, 26)
gui.setRange(spin, 0, 100)
gui.setBuddy(spin, spinEdit)
gui.onChange(spin, function(_, value)
    gui.setText(result, "Spin value: " .. tostring(value))
end)

-- Canvas drawing
local canvas = gui.createCanvas(window, 20, 320, 340, 190)
gui.onPaint(canvas, function(c)
    gui.clearCanvas(c, 0xFFFFFF)
    gui.drawLine(c, 10, 10, 325, 10, 0x2563EB, 2)
    gui.drawRect(c, 15, 25, 90, 65, 0x166534)
    gui.fillRect(c, 125, 25, 90, 65, 0xBBF7D0)
    gui.drawEllipse(c, 235, 25, 90, 65, 0xB45309)
    gui.fillEllipse(c, 15, 110, 90, 55, 0xBFDBFE)
    gui.drawText(c, "Drawing with GDI", 125, 130, 0x111827)
end)

-- Dialogs, clipboard, colors and fonts
local openButton = gui.createButton(window, "Open file", 390, 350, 110, 30)
gui.onClick(openButton, function()
    local path = gui.openFileDialog("Lua files|*.lua|All files|*.*", "Open a file")
    if path then gui.setText(result, "Selected: " .. path) end
end)

local folderButton = gui.createButton(window, "Select folder", 510, 350, 120, 30)
gui.onClick(folderButton, function()
    local path = gui.selectFolder("Select a folder")
    if path then gui.setText(result, "Folder: " .. path) end
end)

local colorButton = gui.createButton(window, "Choose color", 640, 350, 115, 30)
gui.onClick(colorButton, function()
    local color = gui.chooseColor(0x2456A6, window)
    if color then
        gui.setColor(result, 0x202020, color)
        gui.setText(result, string.format("Background color: #%06X", color))
    end
end)

local fontButton = gui.createButton(window, "Choose font", 765, 350, 110, 30)
gui.onClick(fontButton, function()
    local face, size, bold, italic, color = gui.chooseFont("Segoe UI", 10, false, false, window)
    if face then
        gui.setFont(result, face, size, bold, italic)
        gui.setText(result, string.format("Font: %s, %d pt", face, size))
        gui.setColor(result, color, 0xFFFFFF)
    end
end)

local copyButton = gui.createButton(window, "Copy text", 390, 390, 110, 30)
gui.onClick(copyButton, function()
    gui.clipboardSet(gui.getText(result))
    gui.messageBox("Copied.", "Clipboard")
end)
local pasteButton = gui.createButton(window, "Paste text", 510, 390, 110, 30)
gui.onClick(pasteButton, function()
    local text = gui.clipboardGet()
    if text then gui.setText(result, text) end
end)

-- File drop and global hotkey (Ctrl+N)
gui.enableFileDrop(window, true)
gui.onDropFiles(window, function(_, files)
    if #files > 0 then
        gui.setText(result, "Dropped: " .. files[1] .. " (" .. #files .. " file(s))")
    end
end)

gui.onHotKey(window, function(_, id, modifiers, key)
    if id == 1 then
        gui.setText(result, "Hotkey received: Ctrl+N")
    end
end)
local hotKeyRegistered = gui.registerHotKey(window, 1, gui.MOD_CONTROL + gui.MOD_NOREPEAT, string.byte("N"))

-- Tooltip, window events, sizing and system details
local tooltip = gui.createToolTip(window)
gui.setToolTip(tooltip, greet, "Click to greet the entered name")
gui.onResize(window, function(_, width, height)
    gui.setStatusText(status, string.format("Window: %d x %d", width, height))
end)
gui.onKeyDown(window, function(_, key)
    if key == 27 then gui.closeWindow(window) end -- Escape
end)
gui.onClose(window, function()
    gui.killTimer(window, timer)
    if hotKeyRegistered then gui.unregisterHotKey(window, 1) end
    return true
end)

gui.showWindow(window)
gui.messageLoop()
