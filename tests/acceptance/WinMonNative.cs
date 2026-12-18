using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.ComponentModel;
using System.Diagnostics;
using System.Security.Principal;
using Microsoft.Win32.SafeHandles;

public static class WinMonNative
{
    public delegate bool EnumWindowProc(IntPtr window, IntPtr parameter);

    [StructLayout(LayoutKind.Sequential)]
    public struct Rect
    {
        public int left;
        public int top;
        public int right;
        public int bottom;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct Point
    {
        public int x;
        public int y;
    }

    [DllImport("user32.dll")]
    static extern bool GetCursorPos(out Point point);
    [DllImport("user32.dll")]
    static extern bool SetCursorPos(int x, int y);

    [StructLayout(LayoutKind.Sequential)]
    struct MouseInput
    {
        public int x;
        public int y;
        public uint data;
        public uint flags;
        public uint time;
        public IntPtr extra;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct Input
    {
        public uint type;
        public MouseInput mouse;
    }

    [DllImport("user32.dll")]
    static extern uint SendInput(uint count, Input[] inputs, int size);

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct NotifyIconData
    {
        public uint size;
        public IntPtr window;
        public uint id;
        public uint flags;
        public uint callback;
        public IntPtr icon;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string tip;
        public uint state;
        public uint stateMask;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string info;
        public uint timeout;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
        public string infoTitle;
        public uint infoFlags;
        public Guid guid;
        public IntPtr balloonIcon;
    }

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    static extern bool Shell_NotifyIcon(uint message, ref NotifyIconData data);
    [DllImport("user32.dll")]
    static extern bool EnumWindows(EnumWindowProc callback, IntPtr parameter);
    [DllImport("user32.dll")]
    static extern bool EnumChildWindows(IntPtr parent, EnumWindowProc callback, IntPtr parameter);
    [DllImport("user32.dll")]
    static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern int GetWindowText(IntPtr window, StringBuilder text, int capacity);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern int GetClassName(IntPtr window, StringBuilder text, int capacity);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindow(string name, string title);
    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")]
    public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")]
    public static extern uint GetDpiForWindow(IntPtr window);
    [DllImport("user32.dll")]
    public static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam,
                                          IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern uint RegisterWindowMessage(string message);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr SendMessageTimeout(IntPtr window, uint message, IntPtr wParam,
                                            IntPtr lParam, uint flags, uint timeout,
                                            out UIntPtr result);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern bool SetProp(IntPtr window, string name, IntPtr value);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr GetProp(IntPtr window, string name);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern int GetMenuString(IntPtr menu, uint item, StringBuilder text, int capacity,
                                    uint flags);
    [DllImport("user32.dll")]
    static extern int GetMenuItemCount(IntPtr menu);
    [DllImport("user32.dll")]
    static extern bool GetMenuItemRect(IntPtr window, IntPtr menu, uint item, out Rect bounds);
    [DllImport("user32.dll")]
    static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);

    static WinMonNative()
    {
        SetThreadDpiAwarenessContext(new IntPtr(-4));
    }

    public static IntPtr FindTopLevel(uint process, string title, string className)
    {
        IntPtr result = IntPtr.Zero;
        EnumWindows(
            (window, parameter) =>
            {
                uint owner;
                GetWindowThreadProcessId(window, out owner);
                if (owner != process)
                {
                    return true;
                }
                var actualTitle = new StringBuilder(256);
                var actualClass = new StringBuilder(256);
                GetWindowText(window, actualTitle, 256);
                GetClassName(window, actualClass, 256);
                if ((string.IsNullOrEmpty(title) || title == actualTitle.ToString()) &&
                    (string.IsNullOrEmpty(className) || className == actualClass.ToString()))
                {
                    result = window;
                    return false;
                }
                return true;
            },
            IntPtr.Zero);
        return result;
    }

    public static IntPtr[] Strips(uint process)
    {
        var result = new List<IntPtr>();
        var taskbar = FindWindow("Shell_TrayWnd", null);
        if (taskbar == IntPtr.Zero)
        {
            return result.ToArray();
        }
        EnumChildWindows(taskbar,
                         (window, parameter) =>
                         {
                             uint owner;
                             GetWindowThreadProcessId(window, out owner);
                             if (owner == process)
                             {
                                 result.Add(window);
                             }
                             return true;
                         },
                         IntPtr.Zero);
        return result.ToArray();
    }

    public static string DescribeWindows(uint process)
    {
        var result = new StringBuilder();
        EnumWindows(
            (window, parameter) =>
            {
                uint owner;
                GetWindowThreadProcessId(window, out owner);
                if (owner == process)
                {
                    var title = new StringBuilder(256);
                    var name = new StringBuilder(256);
                    GetWindowText(window, title, 256);
                    GetClassName(window, name, 256);
                    result.AppendLine(name.ToString() + ": " + title.ToString());
                }
                return true;
            },
            IntPtr.Zero);
        return result.ToString();
    }

    public static void SendAndWait(IntPtr window, uint message)
    {
        UIntPtr result;
        if (SendMessageTimeout(window, message, IntPtr.Zero, IntPtr.Zero, 2, 5000, out result) ==
            IntPtr.Zero)
        {
            throw new Exception("Window did not acknowledge message " + message);
        }
    }

    static Point savedCursor;
    static bool cursorSaved;

    public static void RestoreCursor()
    {
        if (cursorSaved)
        {
            SetCursorPos(savedCursor.x, savedCursor.y);
        }
        cursorSaved = false;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct NotifyIconIdentifier
    {
        public uint size;
        public IntPtr window;
        public uint id;
        public Guid guid;
    }

    [DllImport("shell32.dll")]
    static extern int Shell_NotifyIconGetRect(ref NotifyIconIdentifier icon, out Rect bounds);

    public static bool HasTrayIcon(IntPtr sink)
    {
        var icon = new NotifyIconIdentifier { size = (uint)Marshal.SizeOf<NotifyIconIdentifier>(),
                                              window = sink, id = 1 };

        return Shell_NotifyIconGetRect(ref icon, out Rect bounds) >= 0;
    }

    [DllImport("advapi32.dll", SetLastError = true)]
    static extern bool OpenProcessToken(SafeProcessHandle process, uint access,
                                        out SafeAccessTokenHandle token);

    [DllImport("advapi32.dll", SetLastError = true)]
    static extern bool GetTokenInformation(SafeAccessTokenHandle token, int info, out int elevation,
                                           int length, out int returned);

    public static bool MatchesIdentity(Process process, string sid, bool elevated)
    {
        const uint tokenQuery = 8;
        const int tokenElevation = 20;
        if (!OpenProcessToken(process.SafeHandle, tokenQuery, out SafeAccessTokenHandle token))
        {
            throw new Win32Exception(Marshal.GetLastWin32Error());
        }

        using (token) using (var identity = new WindowsIdentity(token.DangerousGetHandle()))
        {
            if (!GetTokenInformation(token, tokenElevation, out int value, sizeof(int),
                                     out int size))
            {
                throw new Win32Exception(Marshal.GetLastWin32Error());
            }

            return size == sizeof(int) && (value != 0) == elevated && identity.User.Value == sid;
        }
    }

    public static void ForgetTestTrayIcon(IntPtr sink)
    {
        var data = new NotifyIconData { size = (uint)Marshal.SizeOf(typeof(NotifyIconData)),
                                        window = sink, id = 1 };
        if (!Shell_NotifyIcon(2, ref data))
        {
            throw new Exception("Cannot simulate Explorer losing the test tray icon");
        }
    }

    [DllImport("user32.dll")]
    static extern uint GetMenuState(IntPtr menu, uint index, uint flags);
    [DllImport("user32.dll")]
    static extern int GetWindowLongW(IntPtr window, int index);
    [DllImport("user32.dll")]
    static extern IntPtr GetWindow(IntPtr window, uint command);

    public static IntPtr FloatingBody(uint process)
    {
        IntPtr body = IntPtr.Zero;
        EnumWindows(
            (window, parameter) =>
            {
                GetWindowThreadProcessId(window, out uint owner);
                if (owner != process || !IsWindowVisible(window))
                {
                    return true;
                }

                const int layered = 0x80000;
                const int transparent = 0x20;
                int style = GetWindowLongW(window, -20);
                if ((style & (layered | transparent)) != layered ||
                    GetWindow(window, 4) == IntPtr.Zero)
                {
                    return true;
                }
                body = window;
                return false;
            },
            IntPtr.Zero);
        return body;
    }

    static IntPtr PopupMenu(IntPtr popup)
    {
        UIntPtr result;
        if (SendMessageTimeout(popup, 0x01e1, IntPtr.Zero, IntPtr.Zero, 2, 5000, out result) ==
            IntPtr.Zero)
        {
            throw new Exception("Cannot inspect native menu");
        }
        return new IntPtr(unchecked((long)result.ToUInt64()));
    }

    public static string NetworkChoice(IntPtr popup, uint index, bool expectedChecked)
    {
        var menu = PopupMenu(popup);
        const uint byPosition = 0x400;
        const uint checkedFlag = 8;
        var label = new StringBuilder(512);
        if (GetMenuString(menu, index, label, label.Capacity, byPosition) == 0)
        {
            throw new Exception("Network choice unavailable at index " + index);
        }

        uint state = GetMenuState(menu, index, byPosition);
        if (state == uint.MaxValue || ((state & checkedFlag) != 0) != expectedChecked)
        {
            throw new Exception("Unexpected network selection for " + label);
        }
        return label.ToString();
    }

    public static void ClickMenuLabel(IntPtr popup, string label)
    {
        var menu = PopupMenu(popup);
        for (uint i = 0; i < GetMenuItemCount(menu); ++i)
        {
            var name = new StringBuilder(256);
            GetMenuString(menu, i, name, 256, 0x400);
            if (name.ToString() != label)
            {
                continue;
            }
            Rect bounds;
            if (!GetMenuItemRect(IntPtr.Zero, menu, i, out bounds))
            {
                throw new Exception("Menu item bounds missing: " + label);
            }
            if (!cursorSaved)
            {
                cursorSaved = GetCursorPos(out savedCursor);
            }
            if (!cursorSaved ||
                !SetCursorPos((bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2))
            {
                throw new Exception("Cannot position pointer on menu item");
            }
            var inputs = new[] { new Input { mouse = new MouseInput { flags = 2 } },
                                 new Input { mouse = new MouseInput { flags = 4 } } };
            if (SendInput(2, inputs, Marshal.SizeOf(typeof(Input))) != 2)
            {
                throw new Exception("Menu mouse input rejected");
            }
            return;
        }
        throw new Exception("Menu item missing: " + label);
    }

    public static IntPtr FindSubmenu(uint process, IntPtr parent)
    {
        IntPtr result = IntPtr.Zero;
        EnumWindows(
            (window, parameter) =>
            {
                uint owner;
                GetWindowThreadProcessId(window, out owner);
                var name = new StringBuilder(256);
                GetClassName(window, name, 256);
                if (window != parent && owner == process && name.ToString() == "#32768")
                {
                    result = window;
                    return false;
                }
                return true;
            },
            IntPtr.Zero);
        return result;
    }
}
