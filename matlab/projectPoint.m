function [uv, depth] = projectPoint(cam, X)
% 三維點投影到影像（像素），depth 為沿視線的距離
q = (X - cam.C)*cam.R';  depth = q(:,3);
uv = q(:,1:2)./depth.*cam.f;
end
