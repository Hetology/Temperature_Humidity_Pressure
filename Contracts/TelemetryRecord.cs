namespace Temperature_Humidity_Pressure.Contracts
{
    public class TelemetryRecord
    {
        public string DeviceId { get; set; } = "";
        public DateTime TimestampUtc { get; set; }
        public double TempC { get; set; }
        public double HumidityRH { get; set; }
        public double PressurePa { get; set; }
        public string? RemoteIp { get; set; }
    }
}
