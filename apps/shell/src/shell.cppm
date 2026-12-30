// odesk.shell: the interface of a desktop, a program like any other. It draws two layers, `ground` beneath the windows and
// `over` above them, both as large as the screen, and says where the windows are drawn while they move; the windows'
// pictures are the desktop's own. What is on the layers is plugins' (`desk@1`).
//
//   :desk    the desktop it is the interface of: its facts as they come, what is asked of it, the ways' frames
//   :ways    where every window is drawn at a moment, on its way to where it is
//   :stands  how the desktop stands, kept in each version of the interface
//   :pointer the person's pointer as a view, drawn into the pictures the desktop shows
//   :layers  the two layers, their places and the plugins in them
export module odesk.shell;

export import :desk;
export import :ways;
export import :stands;
export import :pointer;
export import :layers;
