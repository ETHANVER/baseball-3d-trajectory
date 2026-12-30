function cam = makeCamera(C, yaw, pitch, f, sz)
% 針孔攝影機：位置 C、水平角 yaw（0 度朝投手，向右為正）、俯角 pitch（向下為正）、焦距 f = [fx fy]（像素）
% 影像座標以畫面中心為原點，向右、向下為正
if nargin < 4, f = [1144.084 643.547]; end
if nargin < 5, sz = [1920 1080]; end
a = yaw*pi/180;  b = pitch*pi/180;
z = [sin(a)*cos(b) cos(a)*cos(b) -sin(b)];  x = [cos(a) -sin(a) 0];
cam = struct('C', C(:)', 'yaw', yaw, 'pitch', pitch, 'f', f(:)', 'size', sz, 'R', [x; cross(z,x); z]);   % 列向量：影像右、影像下、視線
end
