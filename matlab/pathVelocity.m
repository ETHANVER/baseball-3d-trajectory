function V = pathVelocity(r, a)
% 各節點的速度
V = a(4:6)' + a(7)*r.J{1} + a(8)*r.J{2} + a(9)*r.J{3};
if strcmp(r.model,'physics'), V = V - r.tt*[0 0 r.g]; end
end
