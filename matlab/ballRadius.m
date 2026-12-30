function r = ballRadius(cam, X)
% 球心在 X 時，球在影像上的半徑（像素）
[~, d] = projectPoint(cam, X);  r = sqrt(prod(cam.f))*0.0366./d;
end
