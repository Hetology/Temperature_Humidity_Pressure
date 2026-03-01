namespace Temperature_Humidity_Pressure.Contracts
{
    public class TelemetryDto
    {
        public string DeviceId { get; set; } = "esp32s3-001";
        public long Timestamp { get; set; } = 0;
        public double TempC { get; set; }
        public double HumidityRH { get; set; }
        public double PressurePa { get; set; }
    }
}
