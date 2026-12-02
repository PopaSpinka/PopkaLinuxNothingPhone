import sys
src, dst = sys.argv[1], sys.argv[2]
s = open(src).read()
def rep(old, new, count=1):
    global s
    assert s.count(old) >= 1, old
    s = s.replace(old, new, count)

# 1. state for the raw property interface
rep("""	struct work_struct enable_work;

	/*""", """	struct work_struct enable_work;

	/* raw property access (SM8350 protocol): last value read, last firmware result */
	u32 raw_value;
	u32 raw_result;

	/*""")

# 2. response handling: remember raw value of any GET, accept SET responses
rep("""	switch (opcode) {
	case BATTMGR_BAT_PROPERTY_GET:
		property = le32_to_cpu(resp->intval.property);
		if (property == BATT_MODEL_NAME) {""", """	if (payload_len == sizeof(resp->intval))
		battmgr->raw_value = le32_to_cpu(resp->intval.value);

	switch (opcode) {
	case BATTMGR_BAT_PROPERTY_SET:
	case BATTMGR_USB_PROPERTY_SET:
	case BATTMGR_WLS_PROPERTY_SET:
		/* response payload: property, value (not meaningful), return code */
		if (payload_len == sizeof(resp->intval))
			battmgr->raw_result = le32_to_cpu(resp->intval.result);
		else
			battmgr->raw_result = 0;
		battmgr->error = battmgr->raw_result ? -EIO : 0;
		break;
	case BATTMGR_BAT_PROPERTY_GET:
		property = le32_to_cpu(resp->intval.property);
		if (property == BATT_MODEL_NAME) {""")

# 3. sysfs attribute, root only: "<bat|usb|wls> get <prop>" / "<bat|usb|wls> set <prop> <value>"
rep("""static const struct of_device_id qcom_battmgr_of_variants[] = {""", """/*
 * Raw access to the SM8350-protocol properties of the charger firmware, for properties the
 * power-supply class does not expose (charge current limit, vendor charge enable):
 *   echo "bat get 11"     > battmgr_raw; cat battmgr_raw      -> "<value> <result>"
 *   echo "bat set 10 0"   > battmgr_raw                       -> stop charging
 * Root only. The firmware keeps its own voltage, current and temperature protection.
 */
static ssize_t battmgr_raw_store(struct device *dev, struct device_attribute *attr,
				 const char *buf, size_t count)
{
	struct qcom_battmgr *battmgr = dev_get_drvdata(dev);
	char kind[8], op[8];
	unsigned int prop, value = 0;
	int n, opcode, ret;

	if (battmgr->variant != QCOM_BATTMGR_SM8350)
		return -ENODEV;
	if (!battmgr->service_up)
		return -EAGAIN;

	n = sscanf(buf, "%7s %7s %u %u", kind, op, &prop, &value);
	if (n < 3 || prop > 63)
		return -EINVAL;

	if (!strcmp(kind, "bat"))
		opcode = BATTMGR_BAT_PROPERTY_GET;
	else if (!strcmp(kind, "usb"))
		opcode = BATTMGR_USB_PROPERTY_GET;
	else if (!strcmp(kind, "wls"))
		opcode = BATTMGR_WLS_PROPERTY_GET;
	else
		return -EINVAL;

	if (!strcmp(op, "set")) {
		if (n < 4)
			return -EINVAL;
		opcode += 1;
	} else if (strcmp(op, "get") || (opcode == BATTMGR_BAT_PROPERTY_GET && prop == BATT_MODEL_NAME)) {
		return -EINVAL;
	}

	mutex_lock(&battmgr->lock);
	battmgr->raw_value = 0;
	battmgr->raw_result = 0;
	ret = qcom_battmgr_request_property(battmgr, opcode, prop, value);
	if (ret > 0)
		battmgr->raw_result = ret;
	mutex_unlock(&battmgr->lock);

	if (ret < 0 && ret != -EIO)
		return ret;
	if (ret)
		return -EIO;

	return count;
}

static ssize_t battmgr_raw_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct qcom_battmgr *battmgr = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u %u\\n", battmgr->raw_value, battmgr->raw_result);
}

static DEVICE_ATTR_ADMIN_RW(battmgr_raw);

static struct attribute *qcom_battmgr_attrs[] = {
	&dev_attr_battmgr_raw.attr,
	NULL
};
ATTRIBUTE_GROUPS(qcom_battmgr);

static const struct of_device_id qcom_battmgr_of_variants[] = {""")

rep("""	battmgr->dev = dev;

	psy_cfg.drv_data = battmgr;""", """	battmgr->dev = dev;
	dev_set_drvdata(dev, battmgr);

	ret = devm_device_add_group(dev, &qcom_battmgr_group);
	if (ret)
		return ret;

	psy_cfg.drv_data = battmgr;""")
open(dst, "w").write(s)
