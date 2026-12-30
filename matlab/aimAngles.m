function [yaw, pitch] = aimAngles(C, T)
% 由攝影機位置 C 與注視點 T 求水平角與俯角（度）
d = T(:)' - C(:)';
yaw = atan2(d(1), d(2))*180/pi;  pitch = atan2(-d(3), hypot(d(1), d(2)))*180/pi;
end
