function obs = correctBall(obs, fit, kap)
% 用校正係數修正球心：偏移 = 係數*球在影像上的半徑，半徑由第一次求得的球路估計
for k = 1:numel(obs)
    X = pathPosition(fit, obs(k).t + (k > 1)*fit.dt);
    obs(k).uv = obs(k).uv - ballRadius(obs(k).cam, X)*kap(k,:);
end
end
