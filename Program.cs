// Add using class here
using Microsoft.AspNetCore.DataProtection.KeyManagement;
using Microsoft.AspNetCore.Mvc;
using Microsoft.OpenApi;
using System.Collections.Concurrent;
using Temperature_Humidity_Pressure.Contracts;
var builder = WebApplication.CreateBuilder(args);

// Add services to the container.

builder.Services.AddControllers();
// Learn more about configuring OpenAPI at https://aka.ms/aspnet/openapi
builder.Services.AddOpenApi();
builder.Services.AddEndpointsApiExplorer();
builder.Services.AddSwaggerGen();


var app = builder.Build();

//==========ADDING CODE HERE=========

// Telemetry In-Memory Store
    const string DeviceKey = "abc123";
    const int MaxPointsPerDevice = 2000;

    var latestByDevice = new ConcurrentDictionary<string, TelemetryRecord>();
    var historyByDevice = new ConcurrentDictionary<string, ConcurrentQueue<TelemetryRecord>>();
app.UseDefaultFiles();
app.UseStaticFiles();
// Post /api/telemetry
app.MapPost("/api/telemetry", (TelemetryDto dto, HttpContext http, string? key) =>
{
    // Ưu tiên header (ESP32), nếu không có thì dùng query ?key=...
    var headerKey = http.Request.Headers["X-device-key"].ToString();

    var allowQueryKey = app.Environment.IsDevelopment();
    var providedKey = !string.IsNullOrWhiteSpace(headerKey) ? headerKey : (key ?? "");


    if (providedKey != DeviceKey) return Results.Unauthorized();


    var rec = new TelemetryRecord
    {
        DeviceId = dto.DeviceId,
        TimestampUtc = dto.Timestamp <= 0
            ? DateTime.UtcNow
            : DateTimeOffset.FromUnixTimeSeconds(dto.Timestamp).UtcDateTime,
        TempC = dto.TempC,
        HumidityRH = dto.HumidityRH,
        PressurePa = dto.PressurePa,
        RemoteIp = http.Connection.RemoteIpAddress?.ToString()
    };

    latestByDevice[dto.DeviceId] = rec;

    var q = historyByDevice.GetOrAdd(dto.DeviceId, _ => new ConcurrentQueue<TelemetryRecord>());
    q.Enqueue(rec);

    while (q.Count > MaxPointsPerDevice) q.TryDequeue(out _);

    return Results.Ok(new { ok = true });
})
;
// GET /api/devices
app.MapGet("/api/devices", () =>
{
    var devices = latestByDevice.Keys.ToArray();
    return Results.Ok(devices);
});

// GET recent
app.MapGet("/api/telemetry/recent", (string deviceId, int take) =>
{
    take = Math.Clamp(take, 10, MaxPointsPerDevice);

    if (!historyByDevice.TryGetValue(deviceId, out var q))
        return Results.NotFound();

    var rows = q.ToArray()
        .OrderByDescending(x => x.TimestampUtc)
        .Take(take)
        .OrderBy(x => x.TimestampUtc)
        .ToList();

    return Results.Ok(rows);
});

// Cofigure the Swagger
if (app.Environment.IsDevelopment())
{
    app.UseSwagger();
    app.UseSwaggerUI();
}
// Configure the HTTP request pipeline.
if (app.Environment.IsDevelopment())
{
    app.MapOpenApi();
}

//app.UseHttpsRedirection();

app.UseAuthorization();

app.MapControllers();

app.Run();
